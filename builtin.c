#include "shell.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/**
 * @brief 打印 shell 基本使用帮助信息
 */
static void help(void) {
    printf("command [-arguments] [...]\n");
    printf("type 'exit' to exit\n");
}

/**
 * @brief 实现内置 cd 命令，切换当前工作目录（支持 ~ 和 ~/ 路径展开）
 * @param argc 参数个数
 * @param argv 参数数组，argv[1] 为目标目录路径
 */
static void builtin_cd(int argc, char * const argv[]) {
    if (argc > 2) { // cd abc def
        fprintf(stderr, "usage: cd /path/to/target/dir\n");
        return;
    } else if (argc == 1 || strcmp(argv[1], "~") == 0) { // cd / cd ~
        struct passwd *pw = getpwuid(getuid());
        const char *home = pw ? pw->pw_dir : NULL;
        if (home == NULL) {
            fprintf(stderr, "cd: cannot determine home directory\n");
            return;
        }
        printf("we want change director to %s\n", home);
        if (chdir(home) == -1) {
            perror("cd");
            return;
        }
    } else if (argv[1][0] == '~' && argv[1][1] == '/') { // cd ~/...
        struct passwd *pw = getpwuid(getuid());
        const char *home = pw ? pw->pw_dir : NULL;
        if (home == NULL) {
            fprintf(stderr, "cd: cannot determine home directory\n");
            return;
        }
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

/**
 * @brief 实现内置 del 命令，删除当前目录下的指定文件列表
 * @param argc 参数个数
 * @param argv 参数数组，argv[1..argc-1] 为待删除的文件名列表
 */
static void builtin_del(int argc, char * const argv[]) {
    if (argc < 2) {
        fprintf(stderr, "usage: del file1 [file2 ...]\n");
        return;
    }

    for (int i = 1; i < argc; i++) {
        const char *name = argv[i];
        // 只允许当前目录下的文件名（不允许输入 . / .. 及路径分隔符）
        if (name[0] == '\0' || strchr(name, '/') != NULL ||
            strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
            fprintf(stderr, "del: '%s': only files in current directory are allowed\n", name);
            continue;
        }
        // 用 lstat 检查文件是否存在且不是目录
        struct stat st;
        if (lstat(name, &st) == -1) {
            perror(name);
            continue;
        }
        if (S_ISDIR(st.st_mode)) {
            fprintf(stderr, "del: cannot remove '%s': Is a directory\n", name);
            continue;
        }
        // 调用 unlink 来删除文件
        if (unlink(name) == -1) {
            perror(name);
            continue;
        }
    }
}

/**
 * @brief move 跨文件系统时采用读出、写入、删除的方式兜底
 * @param src 源文件路径（仅支持普通文件）
 * @param dst 目标文件路径
 * @return 成功返回 0，失败返回 -1 并设置 errno
 */
static int copy_and_unlink(const char *src, const char *dst) {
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
 * @param path 源路径字符串
 * @param out  存放提取结果的输出缓冲区
 * @param size 输出缓冲区大小
 */
static void get_basename(const char *path, char *out, size_t size) {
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

/**
 * @brief 实现内置 move 命令，支持文件/目录重命名、移动到目录及跨分区普通文件移动
 * @param argc 参数个数
 * @param argv 参数数组，argv[1..argc-2] 为源路径，argv[argc-1] 为目标路径
 */
static void builtin_move(int argc, char * const argv[]) {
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

/**
 * @brief 判断命令名是否为内置命令
 * @param name 待检查的命令名称
 * @return 为内置命令返回 true，否则返回 false
 */
bool is_builtin(const char *name) {
    if (name == NULL) return false;
    return strcmp(name, "exit") == 0 ||
           strcmp(name, "help") == 0 ||
           strcmp(name, "cd")   == 0 ||
           strcmp(name, "del")  == 0 ||
           strcmp(name, "move") == 0;
}

/**
 * @brief 执行内置命令（调用前应通过 is_builtin 确认）
 * @param argc 参数个数
 * @param argv 参数数组，argv[0] 为内置命令名
 */
void run_builtin(int argc, char * const argv[]) {
    if (argc == 0) return;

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
    }
}
