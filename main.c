#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <unistd.h>
#include <pwd.h>
#include <limits.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <readline/readline.h>
#include <readline/history.h>
#define MAX_LEN 64

const char *user = "maxingzhi";
char host[256];
char cwd[PATH_MAX];
char show[PATH_MAX];
char sign;

/**
 * @brief 获取用户名、主机名、当前工作目录以及用户权限用于shell显示
 */
void get_prompt(char *prompt, size_t s) {
    // 获取主机名
    if (gethostname(host, sizeof(host)) == -1) strcpy(host, "unknown");
    host[sizeof(host) - 1] = '\0';   // 防止截断时不以 \0 结尾
    
    // 获取当前工作目录，家目录以 ~ 形式显示 
    if (getcwd(cwd, sizeof(cwd)) == NULL) strcpy(cwd, "?");

    // printf("prompt path is %s\n", cwd);

    struct passwd *pw = getpwuid(getuid());
    const char *home = pw ? pw->pw_dir : NULL;
    size_t hl = home ? strlen(home) : 0;
    if (hl > 1 && strncmp(cwd, home, hl) == 0 &&
        (cwd[hl] == '/' || cwd[hl] == '\0')) {
        snprintf(show, sizeof(show), "~%s", cwd + hl);
    } else {
        snprintf(show, sizeof(show), "%s", cwd); 
    }

    // 获取用户权限
    sign = (geteuid() == 0) ? '#' : '$';

    snprintf(prompt, s, "%s@%s:%s%c", user, host, show, sign);
}

/**
 * @brief 如果是最新shell，通过readline输出为红色；如果是旧shell，通过printf输出为蓝色
 */
void build_prompt(char *out, size_t s, int is_current, int for_readline) {
    const char *c_path = is_current ? "\033[31m" : "\033[94m"; // 新红旧蓝
    const char *c_user = "\033[32m";
    const char *c_def  = "\033[0m";

    if (for_readline) {
        snprintf(out, s,
            "\001%s\002%s@%s\001%s\002:\001%s\002%s\001%s\002%c ",
            c_user, user, host, c_def, c_path, show, c_def, sign);
    } else {
        snprintf(out, s,
            "%s%s@%s%s:%s%s%s%c ",
            c_user, user, host, c_def, c_path, show, c_def, sign);
    }
}

/**
 * @brief 用户按下回车之后，将上一行重新绘制为蓝色
 */
void redraw_old_prompt(const char *line) {
    char prompt_old[PATH_MAX + 512];
    build_prompt(prompt_old, sizeof(prompt_old), 0, 0);  // 旧样式（蓝色）

    // 上移一行 → 回到行首 → 清行 → 用蓝色重绘 提示符+命令
    printf("\033[A\r\033[2K%s%s\n", prompt_old, line);
    fflush(stdout);
}

/**
 * @brief 将readline读取的输入按空格拆分成指令和参数
 */
int parse_command(char *line, char* argv[]) {
    int argc = 0;
    char *p = strtok(line, " \t\r\n"); // 
    while (p != NULL && argc < MAX_LEN - 1) {
        argv[argc++] = p;
        p = strtok(NULL, " \t\r\n");
    }
    argv[argc] = NULL;
    return argc;
}

void help() {
    printf("command [-arguments] [...]\n");
    printf("type 'exit' to exit\n");
}

void builtin_cd(int argc, char *argv[]) {
    if (argc > 2) { // cd abc def
        fprintf(stderr, "usage: cd /path/to/target/dir\n");
        return;
    } else if (argc == 1 || strcmp(argv[1] ,"~") == 0) { // cd / cd ~
        struct passwd *pw = getpwuid(getuid());
        const char *home = pw ? pw->pw_dir : NULL;
        printf("we want change director to %s\n", home);
        if (chdir(home) == -1) {
            perror("cd");
            return;
        }
    } else if (argv[1][0] == '~' && argv[1][1] == '/') { // cd ~/...
        struct passwd *pw = getpwuid(getuid());
        const char *home = pw ? pw->pw_dir : NULL;
        char path[PATH_MAX];
        snprintf(path, sizeof(path), "%s%s", home, argv[1] + 1);
        printf("we want change director to %s\n", path);
        if (chdir(path) == -1) {
            perror("cd");
            return;
        }
    } else { // cd /target/path/...
        char *path = argv[1];
        printf("we want change director to %s\n", path);
        if (chdir(path) == -1) {
            perror("cd");
            return;
        }
    }
}

void builtin_del(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "usage: del file1 [file2 ...]\n");
        return;
    }

    for (int i = 1; i < argc; i++) {
        const char *name = argv[i];
        // 只允许当前目录下的文件名（不允许输入. / ..及路径分隔符
        if (name[0] == '\0' || strchr(name, '/') != NULL ||
            strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
            fprintf(stderr, "del: '%s': only files in current directory are allowed\n", name);
            continue;
        }
        // 用lstat检查文件是否存在且不是目录
        struct stat st;
        if (lstat(name, &st) == -1) {
            perror(name);
            continue;
        }
        if (S_ISDIR(st.st_mode)) {
            fprintf(stderr, "del: cannot remove '%s': Is a directory\n", name);
            continue;
        }
        // 调用unlink来删除文件
        if (unlink(name) == -1) {
            perror(name);
            continue;
        }
    }
}

/**
 * @brief move跨文件系统时采用读出、写入、删除的方式兜底
 */
int copy_and_unlink(const char *src, const char *dst) {
    struct stat st;
    if (lstat(src, &st) == -1) return -1;
    if (!S_ISREG(st.st_mode)) {
        errno = EXDEV; // 目录跨分区移动通常需要递归，这里保持简洁
        return -1;
    }

    int in_fd = open(src, O_RDONLY);
    if (in_fd == -1) return -1;

    int out_fd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, st.st_mode & 0777);
    if (out_fd == -1) {
        close(in_fd);
        return -1;
    }

    char buf[4096];
    ssize_t n;
    while ((n = read(in_fd, buf, sizeof(buf))) > 0) {
        ssize_t written = 0;
        while (written < n) {
            ssize_t w = write(out_fd, buf + written, n - written);
            if (w == -1) {
                close(in_fd);
                close(out_fd);
                unlink(dst); // 写入失败，清理半成品
                return -1;
            }
            written += w;
        }
    }

    close(in_fd);
    if (close(out_fd) == -1 || n == -1) {
        unlink(dst);
        return -1;
    }
    return unlink(src);
}

/**
 * @brief 从被移动文件的路径中提取文件名，同时兼容路径末尾为'/'的情况
 */
void get_basename(const char *path, char *out, size_t size) {
    size_t len = strlen(path);
    while (len > 1 && path[len - 1] == '/') len--; // 去掉末尾多余的'/'

    // 文件名开始于从后往前第一个不为'/'的位置
    size_t start = len;
    while (start > 0 && path[start - 1] != '/') start--; 

    size_t blen = len - start;
    if (blen >= size) blen = size - 1;
    memcpy(out, path + start, blen);
    out[blen] = '\0';
}

void builtin_move(int argc, char *argv[]) {
    if (argc < 3) {
        fprintf(stderr, "usage: move <src>... <dst>\n");
        return;
    }

    const char *dst = argv[argc - 1];
    struct stat dst_st;
    int dst_is_dir = (stat(dst, &dst_st) == 0 && S_ISDIR(dst_st.st_mode));

    // 多源文件时，目标必须是已存在的目录
    if (argc > 3 && !dst_is_dir) {
        fprintf(stderr, "move: target '%s' is not a directory\n", dst);
        return;
    }

    for (int i = 1; i < argc - 1; i++) {
        const char *src = argv[i];
        char target[PATH_MAX];

        if (dst_is_dir) {
            char base[NAME_MAX + 1];
            get_basename(src, base, sizeof(base));
            size_t dlen = strlen(dst);
            int n = (dlen > 0 && dst[dlen - 1] == '/')
                ? snprintf(target, sizeof(target), "%s%s", dst, base)
                : snprintf(target, sizeof(target), "%s/%s", dst, base);
            if (n < 0 || (size_t)n >= sizeof(target)) {
                fprintf(stderr, "move: path too long\n");
                continue;
            }
        } else {
            snprintf(target, sizeof(target), "%s", dst);
        }

        if (rename(src, target) == -1) {
            if (errno == EXDEV) {
                if (copy_and_unlink(src, target) == -1) {
                    perror("move");
                }
            } else {
                perror("move");
            }
        }
    }
}

void run_external(char *argv[]) {
    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
        return;
    }
    if (pid == 0) { // 子进程
        execvp(argv[0], argv);
        if (errno == ENOENT) {
            fprintf(stderr, "%s: command not found\n", argv[0]);
            _exit(127);
        } else {
            perror(argv[0]);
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
void run_command(int argc, char *argv[]) {
    if (argc == 0) return;
    // 先处理内部命令
    if (strcmp(argv[0], "exit") == 0) {
        exit(EXIT_SUCCESS);
    } else if (strcmp(argv[0], "help") == 0) {
        help();
    } else if (strcmp(argv[0], "cd") == 0) {
        builtin_cd(argc, argv);
    } else if (strcmp(argv[0], "del") == 0) {
        builtin_del(argc, argv);
    } else if (strcmp(argv[0], "move") == 0) {
        builtin_move(argc, argv);
    } else {
        run_external(argv);
    }
}

int main(void) {
    char prompt[PATH_MAX + 512];
    char *argv[MAX_LEN];
    int argc;

    while (1) {
        get_prompt(prompt, sizeof(prompt));
        build_prompt(prompt, sizeof(prompt), 1, 1);
        char *line = readline(prompt);
        if (line == NULL) {
            printf("\n");
            break;
        }
        if (*line) add_history(line);
        redraw_old_prompt(line);

        argc = parse_command(line, argv);
        run_command(argc, argv);

        free(line);
    }
    return 0;
}