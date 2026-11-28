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

// Same layout as consumer.cpp (copied so the lab stays three files).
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
    return "/os_lab4_" + std::to_string(getuid());
}

[[noreturn]] void fail(const char* operation) {
    throw std::runtime_error(std::string(operation) + ": " + std::strerror(errno));
}

constexpr unsigned long max_capacity = 100000; // must match consumer.cpp

unsigned int integer(const char* text, const char* label, unsigned long min, unsigned long max) {
    if (*text == '\0' || !std::all_of(text, text + std::strlen(text),
                                    [](char c) { return c >= '0' && c <= '9'; })) {
        throw std::runtime_error(std::string(label) + " must be a whole number");
    }
    // Too many digits makes strtoul return ULONG_MAX, which the max check rejects.
    const unsigned long value = std::strtoul(text, nullptr, 10);
    if (value < min || value > max) {
        throw std::runtime_error(std::string(label) + " must be between " + std::to_string(min) +
                                 " and " + std::to_string(max));
    }
    return value;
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
    std::snprintf(text, sizeof(text), "%.2f", value);
    return text;
}

class BufferClient {
public:
    int fd = -1;
    void* address = MAP_FAILED;
    std::size_t bytes = 0;
    sem_t* mutex = SEM_FAILED;
    sem_t* empty = SEM_FAILED;
    sem_t* full = SEM_FAILED;

    BufferClient() = default;
    BufferClient(const BufferClient&) = delete;
    BufferClient& operator=(const BufferClient&) = delete;
    ~BufferClient() { close(); }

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
        // The consumer creates mutex last, so if it exists, setup is finished.
        mutex = sem_open((name + "_mutex").c_str(), 0);
        if (mutex == SEM_FAILED) {
            if (errno == ENOENT) return false;
            fail("sem_open mutex");
        }
        empty = sem_open((name + "_empty").c_str(), 0);
        full = sem_open((name + "_full").c_str(), 0);
        fd = shm_open(name.c_str(), O_RDWR, 0600);
        if (empty == SEM_FAILED || full == SEM_FAILED || fd == -1) {
            // Consumer quit halfway through our connect; try again later.
            close();
            return false;
        }
        struct stat info{};
        if (fstat(fd, &info) == -1) fail("fstat");
        bytes = sizeof(SharedBuffer) + capacity * sizeof(Reading);
        if (info.st_size < 0 || static_cast<std::uintmax_t>(info.st_size) != bytes) {
            throw std::runtime_error("buffer size does not match the consumer's");
        }
        address = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (address == MAP_FAILED) fail("mmap");
        if (buffer()->signature != magic || buffer()->capacity != capacity) {
            throw std::runtime_error("shared buffer is not ours (bad signature/capacity)");
        }
        return true;
    }

    SharedBuffer* buffer() const { return static_cast<SharedBuffer*>(address); }
    Reading* readings() const { return reinterpret_cast<Reading*>(buffer() + 1); }

    bool wait(sem_t* semaphore) const {
        while (running) {
            if (kill(buffer()->consumer_pid, 0) == -1 && errno == ESRCH) {
                throw std::runtime_error("consumer stopped");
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
        "  e.g. ./producer NATURALGAS 7.1 0.5 200 40\n"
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
            throw std::runtime_error("unknown commodity (see --help, names are uppercase)");
        }
        const double mean = real(argv[2], "Mean");
        const double deviation = real(argv[3], "Standard deviation");
        if (deviation < 0) throw std::runtime_error("standard deviation cannot be negative");
        const unsigned int interval = integer(argv[4], "Sleep interval", 0, INT_MAX);
        const unsigned int capacity = integer(argv[5], "Buffer size", 1, max_capacity);
        install_handlers();
        BufferClient client;
        bool announced = false;
        while (running && !client.attach(capacity)) {
            if (!announced) {
                log(commodity, "waiting for consumer to initialize shared buffer");
                announced = true;
            }
            sleep_ms(100);
        }
        if (!running) return EXIT_SUCCESS;

        // random_device gives each producer its own seed, even if started together.
        std::mt19937_64 generator(std::random_device{}());
        // normal_distribution needs stddev > 0, so stddev 0 just means "always the mean".
        std::normal_distribution<double> distribution(mean, deviation == 0 ? 1 : deviation);
        while (running) {
            const double price = deviation == 0 ? mean : distribution(generator);
            if (!std::isfinite(price)) throw std::runtime_error("Generated price overflowed; reduce mean/stddev");
            log(commodity, "generating a new value " + price_text(price));
            if (!client.wait(client.empty)) break;
            log(commodity, "trying to get mutex on shared buffer");
            if (!client.wait(client.mutex)) {
                post(client.empty); // give back the slot we reserved
                break;
            }
            Reading reading{};
            std::memcpy(reading.commodity, commodity.c_str(), commodity.size() + 1);
            reading.price = price;
            client.readings()[client.buffer()->tail] = reading;
            client.buffer()->tail = (client.buffer()->tail + 1) % capacity;
            post(client.mutex);
            post(client.full);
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
