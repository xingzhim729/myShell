#ifndef SHELL_H
#define SHELL_H

#include <stdbool.h>
#include <stddef.h>

#define MAX_LEN  64
#define MAX_CMDS 16

typedef struct {
    int argc;
    char *argv[MAX_LEN];
    char *in_file;
    char *out_file;
    int append; // 0表示">"覆盖，1表示">>"追加
} Command;

/* prompt.c */
void get_prompt(void);
void build_prompt(char *out, size_t s, int is_current, int for_readline);
void redraw_old_prompt(const char *line);

/* parser.c */
int parse_command(char *line, Command *cmd);
int parse_pipe(char *line, Command cmds[], int max_cmds);

/* builtin.c */
bool is_builtin(const char *name);
void run_builtin(int argc, char * const argv[]);

/* exec.c */
void run_external(const Command *cmd);
void run_command(const Command *cmd);
void run_pipe(const Command cmds[], int n);

#endif /* SHELL_H */
