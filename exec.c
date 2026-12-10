#include "shell.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

/**
 * @brief open->dup2->close 完成重定向，仅完成
 * @param cmd 包含输入/输出重定向信息的命令结构体指针
 * @return 成功返回 0，打开文件或 dup2 失败返回 -1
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

/**
 * @brief 通过 fork + execvp + waitpid 执行单条外部命令（支持重定向）
 * @param cmd 待执行的命令结构体指针
 */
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
 * @param cmd 待执行的单条命令结构体指针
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

/**
 * @brief      执行单条命令或多重管道命令
 * @param cmds 已解析好的命令数组
 * @param n    命令条数（由 parse_pipe 返回，n>=1）
 */
void run_pipe(const Command cmds[], int n) {
    if (n <= 0) return;
    if (n == 1) {
        run_command(&cmds[0]);
        return;
    }
    if (n > MAX_CMDS) {
        fprintf(stderr, "pipe: too many commands (max %d)\n", MAX_CMDS);
        return;
    }

    pid_t pids[MAX_CMDS];
    int launched = 0;
    int prev_read = -1;

    for (int i = 0; i < n; i++) {
        int fd[2] = {-1, -1};
        if (i < n - 1) { // 执行最后一个 Command 不新建管道
            if (pipe(fd) == -1) {
                perror("pipe");
                break;
            }
        }

        pid_t pid = fork(); // 主进程 pipe 创建的管道读写端引用数量加 1
        if (pid == -1) {
            perror("fork");
            if (fd[0] != -1) close(fd[0]);
            if (fd[1] != -1) close(fd[1]);
            break;
        }

        if (pid == 0) { // 子进程
            if (prev_read != -1) {
                if (dup2(prev_read, STDIN_FILENO) == -1) { // 将上一个缓冲区的读端口复制到 stdin
                    perror("dup2");
                    _exit(EXIT_FAILURE);
                }
                close(prev_read);
            }
            // i = n - 1 时，执行最后一个指令的子进程只需要从上一个管道中读取，不需要向新管道中写入
            if (i < n - 1) { 
                close(fd[0]); // 子进程关闭自己继承的管道缓冲区的读端口，只负责向管道中写入
                if (dup2(fd[1], STDOUT_FILENO) == -1) {
                    perror("dup2");
                    _exit(EXIT_FAILURE);
                }
                close(fd[1]);
            }

            if (cmds[i].in_file != NULL || cmds[i].out_file != NULL) {
                if (apply_redirection(&cmds[i]) == -1) {
                    _exit(EXIT_FAILURE);
                }
            }

            if (is_builtin(cmds[i].argv[0])) {
                run_builtin(cmds[i].argc, cmds[i].argv);
                fflush(stdout);
                _exit(EXIT_SUCCESS);
            }

            execvp(cmds[i].argv[0], cmds[i].argv);
            if (errno == ENOENT) {
                fprintf(stderr, "%s: command not found\n", cmds[i].argv[0]);
                _exit(127);
            } else {
                perror(cmds[i].argv[0]);
                _exit(126);
            }
        } else { // 父进程
            pids[launched++] = pid;
            if (prev_read != -1) {
                close(prev_read);
                prev_read = -1;
            }
            if (i < n - 1) {
                close(fd[1]); // 父进程必须关闭写端，下游才会收到 EOF
                prev_read = fd[0]; // 供下一轮子进程继承该管道的读端
            }
        }
    }

    if (prev_read != -1) {
        close(prev_read);
    }

    for (int i = 0; i < launched; i++) {
        int status;
        while (waitpid(pids[i], &status, 0) == -1) {
            if (errno != EINTR) {
                perror("waitpid");
                break;
            }
        }
    }
}