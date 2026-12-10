#include "shell.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <readline/readline.h>
#include <readline/history.h>

int main(void) {
    char prompt[PATH_MAX + 512];
    Command cmds[MAX_CMDS];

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

        int n = parse_pipe(line, cmds, MAX_CMDS);
        if (n > 0) {
            run_pipe(cmds, n);
        }

        free(line);
    }
    return 0;
}
