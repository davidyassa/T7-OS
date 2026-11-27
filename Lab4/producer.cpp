// Lab 4: ./producer COMMODITY MEAN STDDEV INTERVAL_MS BUFFER_SIZE
// Linux/POSIX. Start ./consumer BUFFER_SIZE; producers may also start first.
#include <algorithm>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <iterator>
#include <limits>
#include <random>
#include <semaphore.h>
#include <signal.h>
#include <stdexcept>
#include <string>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

namespace {
volatile sig_atomic_t running = 1;
void stop(int) { running = 0; }

// This small IPC layout is repeated in consumer.cpp to keep exactly three files.
constexpr std::uint32_t magic = 0x4C414234;
struct Reading {
    char commodity[11];
    double price;
};
struct alignas(Reading) SharedBuffer {
    std::uint32_t signature;
    unsigned int capacity;
    unsigned int head;
    unsigned int tail;
    pid_t consumer_pid;
};
static_assert(sizeof(SharedBuffer) % alignof(Reading) == 0);

constexpr const char* commodities[] = {
    "ALUMINIUM", "COPPER", "COTTON", "CRUDEOIL", "GOLD", "LEAD",
    "MENTHAOIL", "NATURALGAS", "NICKEL", "SILVER", "ZINC"
};

std::string ipc_name() {
    return "/os_lab4_" + std::to_string(static_cast<unsigned long>(getuid()));
}

[[noreturn]] void fail(const char* operation) {
    throw std::runtime_error(std::string(operation) + ": " + std::strerror(errno));
}

unsigned int integer(const char* text, const char* label, bool allow_zero) {
    if (*text == '\0' || !std::all_of(text, text + std::strlen(text),
                                    [](char c) { return c >= '0' && c <= '9'; })) {
        throw std::runtime_error(std::string(label) + " must be a decimal integer");
    }
    errno = 0;
    char* end = nullptr;
    const unsigned long value = std::strtoul(text, &end, 10);
    if (errno == ERANGE || *end != '\0' || value > INT_MAX ||
        (!allow_zero && value == 0)) {
        throw std::runtime_error(std::string(label) + " is out of range");
    }
    return static_cast<unsigned int>(value);
}

double real(const char* text, const char* label) {
    errno = 0;
    char* end = nullptr;
    const double value = std::strtod(text, &end);
    if (errno == ERANGE || end == text || *end != '\0' || !std::isfinite(value)) {
        throw std::runtime_error(std::string(label) + " must be a finite double");
    }
    return value;
}

void sleep_ms(unsigned int milliseconds) {
    timespec remaining{static_cast<time_t>(milliseconds / 1000),
                       static_cast<long>(milliseconds % 1000) * 1000000L};
    while (running && nanosleep(&remaining, &remaining) == -1) {
        if (errno != EINTR) fail("nanosleep");
    }
}

void log(const std::string& commodity, const std::string& message) {
    timespec now{};
    if (clock_gettime(CLOCK_REALTIME, &now) == -1) fail("clock_gettime");
    tm local{};
    if (localtime_r(&now.tv_sec, &local) == nullptr) fail("localtime_r");
    char timestamp[32];
    std::strftime(timestamp, sizeof(timestamp), "%m/%d/%Y %H:%M:%S", &local);
    std::fprintf(stderr, "[%s.%03ld] %s: %s\n", timestamp,
                 now.tv_nsec / 1000000L, commodity.c_str(), message.c_str());
}

std::string price_text(double value) {
    char text[64];
    // Logging uses enough precision for numerical verification of the readings.
    std::snprintf(text, sizeof(text), "%.17g", value);
    return text;
}

class Connection {
public:
    int fd = -1;
    void* address = MAP_FAILED;
    std::size_t bytes = 0;
    sem_t* mutex = SEM_FAILED;
    sem_t* empty = SEM_FAILED;
    sem_t* full = SEM_FAILED;

    Connection() = default;
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;
    ~Connection() { close(); }

    void close() noexcept {
        if (mutex != SEM_FAILED) sem_close(mutex);
        if (empty != SEM_FAILED) sem_close(empty);
        if (full != SEM_FAILED) sem_close(full);
        if (address != MAP_FAILED) munmap(address, bytes);
        if (fd != -1) ::close(fd);
        mutex = empty = full = SEM_FAILED;
        address = MAP_FAILED;
        fd = -1;
    }

    bool attach(unsigned int capacity) {
        const std::string name = ipc_name();
        // The consumer publishes mutex last, after initializing everything else.
        mutex = sem_open((name + "_mutex").c_str(), 0);
        if (mutex == SEM_FAILED) {
            if (errno == ENOENT) return false;
            fail("sem_open mutex");
        }
        empty = sem_open((name + "_empty").c_str(), 0);
        full = sem_open((name + "_full").c_str(), 0);
        fd = shm_open(name.c_str(), O_RDWR, 0600);
        if (empty == SEM_FAILED || full == SEM_FAILED || fd == -1) {
            // The consumer may have shut down while we were connecting.
            close();
            return false;
        }
        struct stat info{};
        if (fstat(fd, &info) == -1) fail("fstat");
        bytes = sizeof(SharedBuffer) + static_cast<std::size_t>(capacity) * sizeof(Reading);
        if (info.st_size < 0 || static_cast<std::uintmax_t>(info.st_size) != bytes) {
            throw std::runtime_error("Buffer size differs from consumer; use the same N");
        }
        address = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (address == MAP_FAILED) fail("mmap");
        if (buffer()->signature != magic || buffer()->capacity != capacity) {
            throw std::runtime_error("Incompatible shared buffer; stop all processes and run make ipc-clean");
        }
        return true;
    }

    SharedBuffer* buffer() const { return static_cast<SharedBuffer*>(address); }
    Reading* readings() const { return reinterpret_cast<Reading*>(buffer() + 1); }

    bool wait(sem_t* semaphore) const {
        while (running) {
            if (kill(buffer()->consumer_pid, 0) == -1 && errno == ESRCH) {
                throw std::runtime_error("Consumer stopped; restart the consumer and producer");
            }
            timespec deadline{};
            if (clock_gettime(CLOCK_REALTIME, &deadline) == -1) fail("clock_gettime");
            deadline.tv_nsec += 250000000L;
            if (deadline.tv_nsec >= 1000000000L) {
                ++deadline.tv_sec;
                deadline.tv_nsec -= 1000000000L;
            }
            if (sem_timedwait(semaphore, &deadline) == 0) return true;
            if (errno != EINTR && errno != ETIMEDOUT) fail("sem_timedwait");
        }
        return false;
    }
};

void post(sem_t* semaphore) {
    if (sem_post(semaphore) == -1) fail("sem_post");
}

void install_handlers() {
    struct sigaction action{};
    action.sa_handler = stop;
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGINT, &action, nullptr) == -1 ||
        sigaction(SIGTERM, &action, nullptr) == -1) fail("sigaction");
}

void usage() {
    std::fprintf(stderr,
        "Usage: ./producer COMMODITY MEAN STDDEV INTERVAL_MS BUFFER_SIZE\n"
        "Example: ./producer NATURALGAS 7.1 0.5 200 40\n"
        "STDDEV and INTERVAL_MS must be nonnegative; BUFFER_SIZE must be positive.\n"
        "Commodities: ALUMINIUM COPPER COTTON CRUDEOIL GOLD LEAD MENTHAOIL\n"
        "             NATURALGAS NICKEL SILVER ZINC\n");
}
} // namespace

int main(int argc, char* argv[]) {
    if (argc == 2 && std::strcmp(argv[1], "--help") == 0) {
        usage();
        return EXIT_SUCCESS;
    }
    if (argc != 6) {
        usage();
        return EXIT_FAILURE;
    }
    try {
        const std::string commodity = argv[1];
        if (commodity.empty() || commodity.size() > 10 ||
            std::none_of(std::begin(commodities), std::end(commodities),
                         [&](const char* name) { return commodity == name; })) {
            throw std::runtime_error("Unknown commodity; use an uppercase name from --help");
        }
        const double mean = real(argv[2], "Mean");
        const double deviation = real(argv[3], "Standard deviation");
        if (deviation < 0) throw std::runtime_error("Standard deviation cannot be negative");
        const unsigned int interval = integer(argv[4], "Sleep interval", true);
        const unsigned int capacity = integer(argv[5], "Buffer size", false);
        if (capacity > SEM_VALUE_MAX ||
            capacity > (std::numeric_limits<std::size_t>::max() - sizeof(SharedBuffer)) / sizeof(Reading)) {
            throw std::runtime_error("Buffer size exceeds the platform limit");
        }
        install_handlers();
        Connection connection;
        bool announced = false;
        while (running && !connection.attach(capacity)) {
            if (!announced) {
                log(commodity, "waiting for consumer to initialize shared buffer");
                announced = true;
            }
            sleep_ms(100);
        }
        if (!running) return EXIT_SUCCESS;

        // Independent seeds prevent concurrently launched producers sharing streams.
        std::random_device entropy;
        timespec now{};
        if (clock_gettime(CLOCK_REALTIME, &now) == -1) fail("clock_gettime");
        std::seed_seq seed{entropy(), entropy(), static_cast<unsigned int>(getpid()),
                           static_cast<unsigned int>(now.tv_nsec),
                           static_cast<unsigned int>(now.tv_sec)};
        std::mt19937_64 generator(seed);
        // sigma == 0 is the constant-price limiting case of a normal distribution.
        std::normal_distribution<double> distribution(mean, deviation == 0 ? 1 : deviation);
        while (running) {
            const double price = deviation == 0 ? mean : distribution(generator);
            if (!std::isfinite(price)) throw std::runtime_error("Generated price overflowed; reduce mean/stddev");
            log(commodity, "generating a new value " + price_text(price));
            if (!connection.wait(connection.empty)) break;
            log(commodity, "trying to get mutex on shared buffer");
            if (!connection.wait(connection.mutex)) {
                post(connection.empty); // Return the reserved slot on interruption.
                break;
            }
            Reading reading{};
            std::memcpy(reading.commodity, commodity.c_str(), commodity.size() + 1);
            reading.price = price;
            connection.readings()[connection.buffer()->tail] = reading;
            connection.buffer()->tail = (connection.buffer()->tail + 1) % capacity;
            post(connection.mutex);
            post(connection.full);
            log(commodity, "placing " + price_text(price) + " on shared buffer");
            log(commodity, "sleeping for " + std::to_string(interval) + " ms");
            sleep_ms(interval);
        }
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "producer: %s\n", error.what());
        return EXIT_FAILURE;
    }
}
