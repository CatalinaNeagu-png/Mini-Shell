// SPDX-License-Identifier: BSD-3-Clause

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#include <fcntl.h>
#include <unistd.h>

#include "cmd.h"
#include "utils.h"

#define READ 0
#define WRITE 1

/**
 * Internal change-directory command.
 */
static bool shell_cd(word_t *dir)
{
	if (dir == NULL || dir->string == NULL)
		return 1;

	if (chdir(dir->string) != 0)
		return 1;

	return 0;
}

/**
 * Internal exit/quit command.
 */
static int shell_exit(void)
{
	return SHELL_EXIT;
}

int shell_redirect(simple_command_t *s, int f_in, int f_out, int f_err)
{
	if (s == NULL)
		return 1;

	if (s->in != NULL) {
		f_in = open(get_word(s->in), O_RDONLY);
		if (f_in < 0)
			return 1;
		dup2(f_in, STDIN_FILENO);
	}

	if (s->out != NULL) {
		if (s->io_flags & IO_OUT_APPEND || s->err) 
			f_out = open(get_word(s->out), O_WRONLY | O_CREAT | O_APPEND, 0644);
		else
			f_out = open(get_word(s->out), O_WRONLY | O_CREAT | O_TRUNC, 0644);

		if (f_out < 0)
			return 1;

		dup2(f_out, STDOUT_FILENO);
	}

	if (s->err != NULL) {
		if (s->io_flags & IO_ERR_APPEND)
			f_err = open(get_word(s->err), O_WRONLY | O_CREAT | O_APPEND, 0644);
		else
			f_err = open(get_word(s->err), O_WRONLY | O_CREAT | O_TRUNC, 0644);

		if (f_err < 0)
			return 1;

		dup2(f_err, STDERR_FILENO);
	}

	return 0;
}

/**
 * Parse a simple command (internal, environment variable assignment,
 * external command).
 */
static int parse_simple(simple_command_t *s, int level, command_t *father)
{
	if (s == NULL || s->verb == NULL || s->verb->string == NULL)
		return 1;

	static const char * const builtin_commands[] = {"cd", "exit", "quit"};
	int i;

	for (i = 0; i < 3; i++) {
		if (strcmp(s->verb->string, builtin_commands[i]) == 0) {
			switch (i) {
			case 0: {
				int f1 = dup(STDIN_FILENO);
				int f2 = dup(STDOUT_FILENO);
				int f3 = dup(STDERR_FILENO);
				int f_in = -1, f_out = -1, f_err = -1;

				if (shell_redirect(s, f_in, f_out, f_err) != 0)
					return 1;

				close(f_in);
				close(f_out);
				close(f_err);
				dup2(f1, STDIN_FILENO);
				dup2(f2, STDOUT_FILENO);
				dup2(f3, STDERR_FILENO);

				return shell_cd(s->params);
			}
			case 1:
			case 2:
				return shell_exit();
			}
		}
	}

	char *command = get_word(s->verb);

	if (strchr(command, '=') != NULL) {
		const char *key = s->verb->string;
		char *value = strchr(command, '=') + 1;

		if (key && value) {
			if (setenv(key, value, 1) != 0)
				return 1;

			return 0;
		}
		return 1;
	}

	pid_t pid = fork();

	if (pid == 0) {
		int f1 = dup(STDIN_FILENO);
		int f2 = dup(STDOUT_FILENO);
		int f3 = dup(STDERR_FILENO);
		int f_in = -1, f_out = -1, f_err = -1;

		if (shell_redirect(s, f_in, f_out, f_err) != 0)
			exit(1);

		char **argv;
		int argc;

		argv = get_argv(s, &argc);

		if (execvp(get_word(s->verb), argv) < 0) {
			fprintf(stderr, "Execution failed for '%s'\n", get_word(s->verb));
			dup2(f1, STDIN_FILENO);
			dup2(f2, STDOUT_FILENO);
			dup2(f3, STDERR_FILENO);
			exit(127);
		}
	} else if (pid > 0) {
		int status;

		waitpid(pid, &status, 0);
		return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
	} else {
		return 1;
	}
	return 0;
}

/**
 * Process two commands in parallel, by creating two children.
 */
static bool run_in_parallel(command_t *cmd1, command_t *cmd2, int level,
		command_t *father)
{
	pid_t pid1, pid2;

	pid1 = fork();

	if (pid1 < 0)
		return 1;
	else if (pid1 == 0)
		exit(parse_command(cmd1, level + 1, father));

	pid2 = fork();

	if (pid2 < 0)
		return 1;
	else if (pid2 == 0)
		exit(parse_command(cmd2, level + 1, father));

	int status1, status2;

	waitpid(pid1, &status1, 0);
	waitpid(pid2, &status2, 0);

	int cmd2_succeeded = WIFEXITED(status2) && (WEXITSTATUS(status2) == 0);

	return !cmd2_succeeded;
}

/**
 * Run commands by creating an anonymous pipe (cmd1 | cmd2).
 */
static bool run_on_pipe(command_t *cmd1, command_t *cmd2, int level,
		command_t *father)
{
	int fd[2];

	if (pipe(fd) < 0)
		return 1;

	pid_t pid1, pid2;

	pid1 = fork();

	if (pid1 < 0) {
		return 1;
	} else if (pid1 == 0) {
		close(fd[READ]);
		dup2(fd[WRITE], STDOUT_FILENO);
		close(fd[WRITE]);
		exit(parse_command(cmd1, level + 1, father));
	}

	pid2 = fork();

	if (pid2 < 0) {
		return 1;
	} else if (pid2 == 0) {
		close(fd[WRITE]);
		dup2(fd[READ], STDIN_FILENO);
		close(fd[READ]);
		exit(parse_command(cmd2, level + 1, father));
	}

	close(fd[READ]);
	close(fd[WRITE]);

	int status1, status2;

	waitpid(pid1, &status1, 0);
	waitpid(pid2, &status2, 0);

	int cmd2_succeeded = WIFEXITED(status2) && (WEXITSTATUS(status2) == 0);

	return !cmd2_succeeded;
}

/**
 * Parse and execute a command.
 */
int parse_command(command_t *c, int level, command_t *father)
{
	if (c == NULL)
		return 1;

	if (c->op == OP_NONE) {
		int rez = parse_simple(c->scmd, level, father);
		return rez;
	}

	switch (c->op) {
	case OP_SEQUENTIAL:
		parse_command(c->cmd1, level + 1, c);
		return parse_command(c->cmd2, level + 1, c);

	case OP_PARALLEL:
		return run_in_parallel(c->cmd1, c->cmd2, level, father);

	case OP_CONDITIONAL_NZERO:
		if (parse_command(c->cmd1, level + 1, c) != 0)
			return parse_command(c->cmd2, level + 1, c);
		return 0;

	case OP_CONDITIONAL_ZERO:
		if (parse_command(c->cmd1, level + 1, c) == 0)
			return parse_command(c->cmd2, level + 1, c);
		return 0;

	case OP_PIPE:
		return run_on_pipe(c->cmd1, c->cmd2, level, father);

	default:
		return SHELL_EXIT;
	}

	return 0;
}
