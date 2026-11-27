// Lab 4: ./consumer BUFFER_SIZE. Stop with Ctrl+C (or SIGTERM).
#include <algorithm>
#include <array>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <iterator>
#include <limits>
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

// Must match producer.cpp. Repeated to keep the lab's three-file deliverable.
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

unsigned int parse_capacity(const char* text) {
    if (*text == '\0' || !std::all_of(text, text + std::strlen(text),
                                    [](char c) { return c >= '0' && c <= '9'; })) {
        throw std::runtime_error("Buffer size must be a positive decimal integer");
    }
    errno = 0;
    char* end = nullptr;
    const unsigned long value = std::strtoul(text, &end, 10);
    if (errno == ERANGE || *end != '\0' || value == 0 || value > INT_MAX ||
        value > SEM_VALUE_MAX ||
        value > (std::numeric_limits<std::size_t>::max() - sizeof(SharedBuffer)) / sizeof(Reading)) {
        throw std::runtime_error("Buffer size is out of range");
    }
    return static_cast<unsigned int>(value);
}

void post(sem_t* semaphore) {
    if (sem_post(semaphore) == -1) fail("sem_post");
}

bool wait(sem_t* semaphore) {
    while (running) {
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

class SharedMemory {
    const std::string name = ipc_name();
    int fd = -1;
    void* address = MAP_FAILED;
    std::size_t bytes = 0;
    bool owns_memory = false;

public:
    sem_t* mutex = SEM_FAILED;
    sem_t* empty = SEM_FAILED;
    sem_t* full = SEM_FAILED;

    SharedMemory() = default;
    SharedMemory(const SharedMemory&) = delete;
    SharedMemory& operator=(const SharedMemory&) = delete;
    ~SharedMemory() {
        // Unlink only objects created by this instance; open producer handles
        // remain valid until their processes close them.
        if (mutex != SEM_FAILED) {
            sem_unlink((name + "_mutex").c_str());
            sem_close(mutex);
        }
        if (full != SEM_FAILED) {
            sem_unlink((name + "_full").c_str());
            sem_close(full);
        }
        if (empty != SEM_FAILED) {
            sem_unlink((name + "_empty").c_str());
            sem_close(empty);
        }
        if (address != MAP_FAILED) munmap(address, bytes);
        if (fd != -1) ::close(fd);
        if (owns_memory) shm_unlink(name.c_str());
    }

    void create(unsigned int capacity) {
        fd = shm_open(name.c_str(), O_RDWR | O_CREAT | O_EXCL, 0600);
        if (fd == -1) {
            if (errno == EEXIST) {
                throw std::runtime_error("A consumer or stale IPC already exists. Stop all lab processes; "
                                         "if none are running, use make ipc-clean");
            }
            fail("shm_open");
        }
        owns_memory = true;
        bytes = sizeof(SharedBuffer) + static_cast<std::size_t>(capacity) * sizeof(Reading);
        if (bytes > static_cast<std::uintmax_t>(std::numeric_limits<off_t>::max())) {
            throw std::runtime_error("Shared memory size exceeds the platform limit");
        }
        if (ftruncate(fd, static_cast<off_t>(bytes)) == -1) fail("ftruncate");
        address = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (address == MAP_FAILED) fail("mmap");
        *buffer() = SharedBuffer{magic, capacity, 0, 0, getpid()};
        empty = sem_open((name + "_empty").c_str(), O_CREAT | O_EXCL, 0600, capacity);
        if (empty == SEM_FAILED) fail("sem_open empty (stop all processes, then make ipc-clean)");
        full = sem_open((name + "_full").c_str(), O_CREAT | O_EXCL, 0600, 0);
        if (full == SEM_FAILED) fail("sem_open full (stop all processes, then make ipc-clean)");
        // Publish this semaphore last: its existence signals completed setup.
        mutex = sem_open((name + "_mutex").c_str(), O_CREAT | O_EXCL, 0600, 1);
        if (mutex == SEM_FAILED) fail("sem_open mutex (stop all processes, then make ipc-clean)");
    }

    SharedBuffer* buffer() const { return static_cast<SharedBuffer*>(address); }
    Reading* readings() const { return reinterpret_cast<Reading*>(buffer() + 1); }
};

int trend(double current, double previous) {
    return (current > previous) - (current < previous);
}

struct Commodity {
    double price = 0;
    double average = 0;
    int price_trend = 0;
    int average_trend = 0;
    std::array<double, 5> history{};
    std::size_t count = 0;
    std::size_t next = 0;

    void update(double value) {
        const double old_price = price;
        const double old_average = average;
        history[next] = value;
        next = (next + 1) % history.size();
        count = std::min(count + 1, history.size());
        long double total = 0;
        for (std::size_t i = 0; i < count; ++i) total += history[i];
        price = value;
        // Before five readings arrive, average only the readings received.
        average = static_cast<double>(total / static_cast<long double>(count));
        price_trend = trend(price, old_price);
        average_trend = trend(average, old_average);
    }
};

const char* arrow(int direction) {
    return direction > 0 ? "\u2191" : (direction < 0 ? "\u2193" : " ");
}

const char* color(int direction) {
    return direction > 0 ? "\033[32m" : (direction < 0 ? "\033[31m" : "\033[36m");
}

class Dashboard {
    bool terminal = isatty(STDOUT_FILENO) != 0;

public:
    Dashboard() {
        if (terminal) std::printf("\033[2J\033[H\033[?25l");
    }
    ~Dashboard() {
        if (terminal) {
            std::printf("\033[0m\033[?25h\n");
            std::fflush(stdout);
        }
    }

    void show(const std::array<Commodity, 11>& prices) const {
        if (terminal) std::printf("\033[H");
        constexpr const char* border = "+------------+----------+----------+\n";
        std::printf("%s| %-10s | %8s | %8s |\n%s", border, "Commodity", "Price", "AvgPrice", border);
        for (std::size_t i = 0; i < prices.size(); ++i) {
            const Commodity& value = prices[i];
            std::printf("| %-10s | %s%7.2lf%s%s | %s%7.2lf%s%s |\n", commodities[i],
                terminal ? color(value.price_trend) : "", value.price, arrow(value.price_trend),
                terminal ? "\033[0m" : "", terminal ? color(value.average_trend) : "",
                value.average, arrow(value.average_trend), terminal ? "\033[0m" : "");
        }
        std::printf("%s", border);
        if (terminal) std::printf("\033[J"); // Erase leftovers if a value shrinks.
        if (std::fflush(stdout) == EOF) fail("dashboard output");
    }
};

void install_handlers() {
    struct sigaction action{};
    action.sa_handler = stop;
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGINT, &action, nullptr) == -1 ||
        sigaction(SIGTERM, &action, nullptr) == -1) fail("sigaction");
    // A closed output pipe should also allow normal IPC cleanup.
    struct sigaction ignored{};
    ignored.sa_handler = SIG_IGN;
    sigemptyset(&ignored.sa_mask);
    if (sigaction(SIGPIPE, &ignored, nullptr) == -1) fail("sigaction");
}

void usage() {
    std::fprintf(stderr,
        "Usage: ./consumer BUFFER_SIZE\n"
        "Example: ./consumer 40\n"
        "Run up to 20 producers with the same positive BUFFER_SIZE.\n"
        "Stop with Ctrl+C or SIGTERM. After SIGKILL, stop all processes and run make ipc-clean.\n");
}
} // namespace

int main(int argc, char* argv[]) {
    if (argc == 2 && std::strcmp(argv[1], "--help") == 0) {
        usage();
        return EXIT_SUCCESS;
    }
    if (argc != 2) {
        usage();
        return EXIT_FAILURE;
    }
    try {
        const unsigned int capacity = parse_capacity(argv[1]);
        install_handlers();
        SharedMemory memory;
        memory.create(capacity);
        std::array<Commodity, 11> prices{};
        Dashboard dashboard;
        dashboard.show(prices); // All commodities start at 0.00.

        while (running) {
            if (!wait(memory.full)) break;
            if (!wait(memory.mutex)) {
                post(memory.full); // Preserve the queued reading on interruption.
                break;
            }
            const Reading reading = memory.readings()[memory.buffer()->head];
            memory.buffer()->head = (memory.buffer()->head + 1) % capacity;
            post(memory.mutex);
            post(memory.empty);

            // Never perform terminal I/O while holding the shared-buffer mutex.
            if (reading.commodity[10] != '\0' || !std::isfinite(reading.price)) {
                throw std::runtime_error("Invalid reading in shared buffer");
            }
            const auto found = std::find_if(std::begin(commodities), std::end(commodities),
                [&](const char* name) { return std::strcmp(name, reading.commodity) == 0; });
            if (found == std::end(commodities)) throw std::runtime_error("Unknown commodity in shared buffer");
            const auto index = static_cast<std::size_t>(found - std::begin(commodities));
            prices[index].update(reading.price);
            dashboard.show(prices);
        }
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "consumer: %s\n", error.what());
        return EXIT_FAILURE;
    }
}
