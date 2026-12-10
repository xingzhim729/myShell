#include "shell.h"

#include <string.h>
#include <stdio.h>

/**
 * @brief 将 readline 读取的输入按空白字符拆分成指令和参数
 * @param line 待解析的单条命令行字符串（会被原地切分修改）
 * @param cmd  输出参数，存放解析得到的参数列表与重定向信息
 * @return 成功返回参数个数 argc（空段返回 0），重定向语法错误返回 -1
 */
int parse_command(char *line, Command *cmd) {
    cmd->argc = 0;
    cmd->in_file = NULL;
    cmd->out_file = NULL;
    cmd->append = 0;

    char *save_arg = NULL;
    char *p = strtok_r(line, " \t\r\n", &save_arg);
    while (p != NULL) {
        if (strcmp(p, ">") == 0) {
            char *file = strtok_r(NULL, " \t\r\n", &save_arg);
            if (file == NULL) {
                fprintf(stderr, "usage: command > [output_file]\n");
                return -1;
            }
            cmd->out_file = file;
            cmd->append = 0;
        } else if (strcmp(p, ">>") == 0) {
            char *file = strtok_r(NULL, " \t\r\n", &save_arg);
            if (file == NULL) {
                fprintf(stderr, "usage: command >> [output_file]\n");
                return -1;
            }
            cmd->out_file = file;
            cmd->append = 1;
        } else if (strcmp(p, "<") == 0) {
            char *file = strtok_r(NULL, " \t\r\n", &save_arg);
            if (file == NULL) {
                fprintf(stderr, "usage: command < [input_file]\n");
                return -1;
            }
            cmd->in_file = file;
        } else if (cmd->argc < MAX_LEN - 1) {
            cmd->argv[(cmd->argc)++] = p;
        }
        p = strtok_r(NULL, " \t\r\n", &save_arg);
    }
    cmd->argv[cmd->argc] = NULL;
    return cmd->argc;
}

/**
 * @brief 按 '|'切分整行管道命令，并逐段调用 parse_command 填入 cmds[]
 * @param line     待解析的完整命令行字符串（会被原地切分修改）
 * @param cmds     输出参数，存放切分并解析后的命令数组
 * @param max_cmds 命令数组cmds的最大容量
 * @return >0 表示解析出的命令条数 n；0 表示空行；-1 表示语法错误或超出 max_cmds
 */
int parse_pipe(char *line, Command cmds[], int max_cmds) {
    char *cur = line;
    while (*cur == ' ' || *cur == '\t' || *cur == '\r' || *cur == '\n') {
        cur++;
    }
    if (*cur == '\0') {
        return 0;
    }

    int count = 0;
    while (1) {
        if (count >= max_cmds) {
            fprintf(stderr, "pipe: too many commands (max %d)\n", max_cmds);
            return -1;
        }

        char *bar = strchr(cur, '|');
        if (bar != NULL) {
            *bar = '\0';
        }

        int ret = parse_command(cur, &cmds[count]);
        if (ret == -1) {
            return -1;
        }
        if (ret == 0) {
            if (bar != NULL || count > 0) {
                fprintf(stderr, "syntax error near '|'\n");
            } else {
                fprintf(stderr, "syntax error: missing command\n");
            }
            return -1;
        }
        count++;

        if (bar == NULL) {
            break;
        }
        cur = bar + 1;
    }

    return count;
}
