// Each protection of the build, proved by trying to break it. Every attempt is
// made in a child process, which must be killed; a child that survives is a
// failure. Also checks that nothing is both writable and executable while both
// shells run.
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <csignal>
#include <cstring>
#include <memory>
#include "check.hpp"
#include "sample.hpp"
using namespace parama;
#if defined(__SANITIZE_ADDRESS__)
constexpr bool kSanitized = true;
#elif defined(__has_feature)
constexpr bool kSanitized = __has_feature(address_sanitizer);
#else
constexpr bool kSanitized = false;
#endif
namespace {
// How the child ended: 0 if it lived, the signal if one killed it, -1 if it
// gave up with an error status (how a sanitizer stops it).
template <typename Do> int attempt(Do what) {
    std::fflush(stdout);
    const pid_t child = fork();
    if (child == 0) {
        if (!freopen("/dev/null", "w", stderr)) _exit(2);
        what();
        _exit(0);
    }
    int status = 0;
    if (child < 0 || waitpid(child, &status, 0) != child) return 0;
    if (WIFSIGNALED(status)) return WTERMSIG(status);
    return WEXITSTATUS(status) == 0 ? 0 : -1;
}
// The hardened build must stop it with the expected signal. A sanitized build
// stops it sooner, in its own way.
bool stopped(int how, int signal) { return kSanitized ? how != 0 : how == signal; }

#if defined(__x86_64__)
constexpr unsigned char kReturn[] = {0xF3, 0x0F, 0x1E, 0xFA, 0xC3}; // endbr64; ret
#else
constexpr unsigned char kReturn[] = {0x5F, 0x24, 0x03, 0xD5, 0xC0, 0x03, 0x5F, 0xD6}; // bti c; ret
#endif
// Calls made-up code, which UBSan's check of what a function pointer points to
// would refuse before the processor had a say.
#if defined(__clang__)
__attribute__((no_sanitize("function")))
#endif
void run_at(void* code) {
    __builtin___clear_cache(static_cast<char*>(code), static_cast<char*>(code) + sizeof kReturn);
    void (*volatile f)() = nullptr;
    std::memcpy(const_cast<void (**)()>(&f), &code, sizeof code);
    f();
}
__attribute__((noinline)) void smash_stack(std::size_t n) {
    char small[16];
    char* p = small;
    asm volatile("" : "+r"(p)); // the compiler no longer knows how long it is
    for (std::size_t i = 0; i < n; ++i) static_cast<volatile char*>(p)[i] = 'A';
    asm volatile("" ::"r"(p) : "memory");
}
__attribute__((noinline)) void overflow_copy(std::size_t n) {
    static const char from[256] = {};
    char small[16];
    std::memcpy(small, from, n);
    asm volatile("" ::"r"(small) : "memory");
}
__attribute__((noinline)) void past_the_end(std::size_t n) {
    const std::string s = "short";
    const std::string_view v = s;
    volatile char c = v[n];
    (void)c;
}
__attribute__((noinline, used)) void victim() { asm volatile(""); } // something to try to write over

// Lines of /proc/self/maps that are writable and executable together.
int writable_and_executable() {
    std::FILE* maps = std::fopen("/proc/self/maps", "r");
    if (!maps) return -1;
    int found = 0;
    char line[512];
    while (std::fgets(line, sizeof line, maps)) {
        const char* perms = std::strchr(line, ' ');
        if (perms && perms[2] == 'w' && perms[3] == 'x') ++found;
    }
    std::fclose(maps);
    return found;
}
} // namespace
int main(int argc, char** argv) {
    if (argc < 2) return 2;
    volatile std::size_t many = 64;
    // A positive control: code in a page made executable on purpose does run, so
    // the failures below come from the protection and not from this test.
    CHECK(attempt([] {
        void* page = mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        std::memcpy(page, kReturn, sizeof kReturn);
        if (mprotect(page, 4096, PROT_READ | PROT_EXEC) != 0) _exit(3);
        run_at(page);
    }) == 0);
    // No executable heap, no executable stack, no writable code.
    CHECK(stopped(attempt([] {
        const auto heap = std::make_unique<unsigned char[]>(64);
        std::memcpy(heap.get(), kReturn, sizeof kReturn);
        run_at(heap.get());
    }), SIGSEGV));
    CHECK(stopped(attempt([] {
        unsigned char local[64];
        std::memcpy(local, kReturn, sizeof kReturn);
        run_at(local);
    }), SIGSEGV));
    CHECK(stopped(attempt([] {
        void (*target)() = victim;
        unsigned char* code = nullptr;
        std::memcpy(&code, &target, sizeof code);
        *static_cast<volatile unsigned char*>(code) = 0;
    }), SIGSEGV));
    // Overflows are caught before they can be used.
    CHECK(stopped(attempt([&] { smash_stack(many); }), SIGABRT));
    CHECK(stopped(attempt([&] { overflow_copy(many); }), SIGABRT));
    CHECK(stopped(attempt([&] { past_the_end(many); }), SIGABRT));
    // Nothing is writable and executable while both shells run.
    const std::vector<std::uint8_t> bytes = read_bytes(argv[1]);
    const auto font = ui::Font::open(bytes);
    CHECK(font != nullptr);
    if (font) {
        preview::Sample sample;
        start::Session session(preview::sample_apps());
        start::Shell phone(*font, session, 390, 844);
        preview::sample_layout(phone);
        sample.install(session);
        ui::Surface frame;
        phone.draw(frame, 1);
        session.locked = false;
        desktop::Desktop desk(*font, session, 1440, 900);
        preview::sample_windows(desk);
        for (int i = 0; i < 60; ++i) desk.advance(1.0f / 60);
        desk.draw(frame);
        CHECK(writable_and_executable() == 0);
    }
    std::printf("%s  hardening%s\n", failures ? "FAIL" : "PASS", kSanitized ? " (sanitized build)" : "");
    return failures ? 1 : 0;
}
