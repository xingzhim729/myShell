#include "shell.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

/**
 * @brief open->dup2->close完成重定向，仅完成
 */
static int apply_redirection(const Command *cmd) {
    if (cmd->in_file != NULL) {
        int fd_in = open(cmd->in_file, O_RDONLY);
        if (fd_in == -1) { // in_file打开失败
            perror(cmd->in_file);
            return -1;
        }
        if (dup2(fd_in, STDIN_FILENO) == -1) { // 将原先指向stdin的fd改为fd_in
            perror("dup2");
            close(fd_in);
            return -1;
        }
        close(fd_in);
    }

    if (cmd->out_file != NULL) {
        int flags = O_WRONLY | O_CREAT | (cmd->append ? O_APPEND : O_TRUNC);
        int fd_out = open(cmd->out_file, flags, 0644);
        if (fd_out == -1) { // out_file打开失败
            perror(cmd->out_file);
            return -1;
        }
        if (dup2(fd_out, STDOUT_FILENO) == -1) { // 将原先指向stdout的fd改为fd_out
            perror("dup2");
            close(fd_out);
            return -1;
        }
        close(fd_out);
    }

    return 0;
}

void run_external(const Command *cmd) {
    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
        return;
    }
    if (pid == 0) { // 子进程
        // 根据重定向文件修改子进程的标准输入/输出
        if (cmd->in_file != NULL || cmd->out_file != NULL) {
            if (apply_redirection(cmd) == -1) {
                _exit(EXIT_FAILURE);
            }
        }
        execvp(cmd->argv[0], cmd->argv);
        if (errno == ENOENT) {
            fprintf(stderr, "%s: command not found\n", cmd->argv[0]);
            _exit(127);
        } else {
            perror(cmd->argv[0]);
            _exit(126);
        }
    } else { // 父进程
        int status;
        while (waitpid(pid, &status, 0) == -1) {
            if (errno != EINTR) {
                perror("waitpid");
                break;
            }
        }
    }
}

/**
 * @brief 执行内部命令和外部命令
 */
void run_command(const Command *cmd) {
    if (cmd->argc == 0) return;

    if (is_builtin(cmd->argv[0])) {
        int saved_in = -1;
        int saved_out = -1;
        bool has_redir = (cmd->in_file != NULL || cmd->out_file != NULL);

        // 先将stdin和stdout的fd复制到到新的文件描述符
        if (has_redir) {
            if (cmd->in_file != NULL)  saved_in  = dup(STDIN_FILENO);
            if (cmd->out_file != NULL) saved_out = dup(STDOUT_FILENO);
        }

        if (!has_redir || apply_redirection(cmd) == 0) {
            run_builtin(cmd->argc, cmd->argv);
            if (cmd->out_file != NULL) {
                fflush(stdout); // 恢复 STDOUT 前先刷新缓冲区到目标文件
            }
        }

        // 再恢复stdin和stdout的fd
        if (saved_in != -1) {
            dup2(saved_in, STDIN_FILENO);
            close(saved_in);
        }
        if (saved_out != -1) {
            dup2(saved_out, STDOUT_FILENO);
            close(saved_out);
        }
    } else {
        run_external(cmd);
    }
}
