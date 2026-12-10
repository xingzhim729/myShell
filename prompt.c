#include "shell.h"

#include <limits.h>
#include <pwd.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char *user = "maxingzhi";
static char host[256];
static char cwd[PATH_MAX];
static char show[PATH_MAX];
static char sign;

/**
 * @brief 获取用户名、主机名、当前工作目录以及用户权限用于shell显示
 */
void get_prompt(void) {
    // 获取主机名
    if (gethostname(host, sizeof(host)) == -1) strcpy(host, "unknown");
    host[sizeof(host) - 1] = '\0';   // 防止截断时不以 \0 结尾

    // 获取当前工作目录，家目录以 ~ 形式显示
    if (getcwd(cwd, sizeof(cwd)) == NULL) strcpy(cwd, "?");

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
}

/**
 * @brief 如果是最新 shell，输出为红色；如果是旧 shell，输出为蓝色
 * @param out          存放拼接后提示符的输出缓冲区
 * @param s            输出缓冲区大小
 * @param is_current   是否为当前活跃提示符（非 0 为红色，0 为蓝色）
 * @param for_readline 是否供 readline 使用（非 0 时用 \001/\002 包裹颜色转义序列）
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
 * @param line 用户刚刚输入的命令行字符串
 */
void redraw_old_prompt(const char *line) {
    char prompt_old[PATH_MAX + 512];
    build_prompt(prompt_old, sizeof(prompt_old), 0, 0);  // 旧样式（蓝色）

    // 上移一行 → 回到行首 → 清行 → 用蓝色重绘 提示符+命令
    printf("\033[A\r\033[2K%s%s\n", prompt_old, line);
    fflush(stdout);
}
