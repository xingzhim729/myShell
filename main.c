#include "shell.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <readline/readline.h>
#include <readline/history.h>

int main(void) {
    char prompt[PATH_MAX + 512];
    Command cmd;

    while (1) {
        get_prompt();
        build_prompt(prompt, sizeof(prompt), 1, 1);

        char *line = readline(prompt);
        if (line == NULL) {
            printf("\n");
            break;
        }
        if (*line) add_history(line);
        redraw_old_prompt(line);

        if (parse_command(line, &cmd) > 0) {
            run_command(&cmd);
        }

        free(line);
    }
    return 0;
}
