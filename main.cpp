#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <sys/ptrace.h>
#include <sys/types.h>
#include <sys/user.h>
#include <sys/wait.h>
#include <unistd.h>

int main() {
    pid_t child = fork();

    if (child == -1) {
        perror("fork");
        return 1;
    }

    if (child == 0) {
        if (ptrace(PTRACE_TRACEME, 0, nullptr, nullptr) == -1) {
            perror("PTRACE_TRACEME");
            _exit(1);
        }

        raise(SIGSTOP);

        char* args[] = {
            const_cast<char*>("ls"),
            const_cast<char*>("-l"),
            nullptr
        };

        execvp(args[0], args);
        perror("execvp");
        _exit(1);
    }

    int status;
    if (waitpid(child, &status, 0) == -1) {
        perror("waitpid");
        return 1;
    }

    if (!WIFSTOPPED(status)) {
        std::cerr << "Child did not stop as expected\n";
        return 1;
    }

    long page_size = sysconf(_SC_PAGESIZE);
    if (page_size <= 0) {
        perror("sysconf");
        return 1;
    }

    while (true) {
        user_regs_struct regs{};

        // Read the registers while the child is stopped.
        if (ptrace(PTRACE_GETREGS, child, nullptr, &regs) == -1) {
            perror("PTRACE_GETREGS");
            break;
        }

        // At this stop, RIP is the address of the next instruction.
        std::uint64_t instruction_address =
            static_cast<std::uint64_t>(regs.rip);

        std::uint64_t virtual_page =
            instruction_address / static_cast<std::uint64_t>(page_size);

        std::printf("Instruction address: 0x%llx  Page: 0x%llx\n",
                    static_cast<unsigned long long>(instruction_address),
                    static_cast<unsigned long long>(virtual_page));

        // Execute exactly one instruction, then wait for the resulting stop.
        if (ptrace(PTRACE_SINGLESTEP, child, nullptr, nullptr) == -1) {
            if (errno != ESRCH) {
                perror("PTRACE_SINGLESTEP");
            }
            break;
        }

        if (waitpid(child, &status, 0) == -1) {
            perror("waitpid");
            break;
        }

        if (WIFEXITED(status)) {
            std::printf("Child exited with status %d\n",
                        WEXITSTATUS(status));
            break;
        }

        if (WIFSIGNALED(status)) {
            std::printf("Child terminated by signal %d\n",
                        WTERMSIG(status));
            break;
        }

        if (!WIFSTOPPED(status)) {
            break;
        }
    }

    return 0;
}
