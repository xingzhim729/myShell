#include "shell.h"

#include <string.h>
#include <stdio.h>

/**
 * @brief 将readline读取的输入按空白字符拆分成指令和参数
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
