
/*
 *
 *
 * Template file.
 * You will need to add more code here to execute the command table.
 *
 * NOTE: You are responsible for fixing any bugs this code may have!
 *
 */

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <string.h>
#include <signal.h>
#include <fcntl.h>
#include <time.h>
#include <glob.h>
#include <wordexp.h>
#include <vector>
#include <string>
#include <cctype>
#include <iostream>
#include <sstream>
#include "command.h"
#include "tokenizer.h"
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <limits.h>

static bool isWord(const Token &t)
{
    return t.type == TOKEN_COMMAND || t.type == TOKEN_ARGUMENT;
}

static bool syntaxError(const std::string &msg)
{
    fprintf(stderr, "myshell: %s\n", msg.c_str());
    return false;
}

// frees a SimpleCommand that was NOT inserted into the Command
static void destroySimple(SimpleCommand *s)
{
    for (int j = 0; j < s->_numberOfArguments; j++)
        free(s->_arguments[j]);
    free(s->_arguments);
    delete s;
}

////////// quote handling (instead of changing `tokenizer.cc`) //////////

// returns the quote char still open at the end of `s`, or 0 if every quote is closed
static char openQuote(const std::string &s)
{
    char q = 0;
    for (char c : s)
    {
        if (q)
        {
            if (c == q)
                q = 0;
        }
        else if (c == '"' || c == '\'')
            q = c;
    }
    return q;
}

// remove (",')
static std::string stripQuotes(const std::string &s)
{
    std::string out;
    char q = 0;
    for (char c : s)
    {
        if (q)
        {
            if (c == q)
                q = 0;
            else
                out += c;
        }
        else if (c == '"' || c == '\'')
            q = c;
        else
            out += c;
    }
    return out;
}

// Re-joins words the tokenizer split inside quotes ("Hello," + "World!" -> "Hello, World!")
// and strips the quotes. Returns false (after printing an error) if a quote is never closed.
static bool fixQuotes(std::vector<Token> &tokens)
{
    std::vector<Token> out;
    for (size_t i = 0; i < tokens.size(); i++)
    {
        Token t = tokens[i];
        while (openQuote(t.value)) // still inside a quote: swallow the next token (even a '|' or '>')
        {
            if (i + 1 >= tokens.size() || tokens[i + 1].type == TOKEN_EOF)
                return syntaxError("syntax error: unterminated quote");
            t.value += " " + tokens[++i].value;
        }
        if (t.type == TOKEN_COMMAND || t.type == TOKEN_ARGUMENT)
            t.value = stripQuotes(t.value);
        out.push_back(t);
    }
    tokens.swap(out);
    return true;
}

void parse(std::vector<Token> &tokens)
{
    if (!fixQuotes(tokens))
        return;
    Command &cmd = Command::_currentCommand;
    SimpleCommand *simple = new SimpleCommand();

    bool ok = true;

    for (size_t i = 0; i < tokens.size() && ok; i++)
    {
        const Token &t = tokens[i];
        switch (t.type)
        {
        case TOKEN_COMMAND:
        case TOKEN_ARGUMENT:
            simple->insertArgument(strdup(t.value.c_str()));
            break;

        case TOKEN_PIPE:
            if (simple->_numberOfArguments == 0)
            {
                ok = syntaxError("syntax error: missing command before '|'");
                break;
            }
            if (cmd._outFile)
            {
                ok = syntaxError("ambiguous output redirect");
                break;
            }
            cmd.insertSimpleCommand(simple);
            simple = new SimpleCommand();
            break;

        case TOKEN_REDIRECT:
        case TOKEN_APPEND:
        case TOKEN_INPUT:
        case TOKEN_ERROR:
        case TOKEN_REDIRECT_AND_ERROR:
        {
            if (i + 1 >= tokens.size() || !isWord(tokens[i + 1]))
            {
                ok = syntaxError("syntax error: missing filename after '" + t.value + "'");
                break;
            }
            const char *file = tokens[i + 1].value.c_str();

            if (t.type == TOKEN_INPUT)
            {
                // e.g. "echo hello | grep h < in.txt"
                if (cmd._inputFile || cmd._numberOfSimpleCommands > 0)
                {
                    ok = syntaxError("ambiguous input redirect");
                    break;
                }
                cmd._inputFile = strdup(file);
            }
            else if (t.type == TOKEN_ERROR)
            {
                if (cmd._errFile)
                {
                    ok = syntaxError("ambiguous error redirect");
                    break;
                }
                cmd._errFile = strdup(file);
            }
            else // (>, >>, >>&)
            {
                // e.g. "echo hello > out.txt | grep h"
                if (cmd._outFile || (t.type == TOKEN_REDIRECT_AND_ERROR && cmd._errFile))
                {
                    ok = syntaxError("ambiguous output redirect");
                    break;
                }
                cmd._outFile = strdup(file);
                cmd._append = (t.type != TOKEN_REDIRECT);
                if (t.type == TOKEN_REDIRECT_AND_ERROR)
                {
                    cmd._errFile = strdup(file);
                    cmd._out_error = 1;
                }
            }
            i++; // consume
            break;
        }
        case TOKEN_BACKGROUND:
            if (simple->_numberOfArguments == 0)
                ok = syntaxError("syntax error: missing command before '&'");
            else if (tokens[i + 1].type != TOKEN_EOF)
                ok = syntaxError("syntax error: '&' must be the last token");
            else
                cmd._background = 1;
            break;

        case TOKEN_EOF:
            if (simple->_numberOfArguments == 0)
            {
                if (cmd._numberOfSimpleCommands > 0)
                    ok = syntaxError("syntax error: missing command after '|'");
                else if (cmd._inputFile || cmd._outFile || cmd._errFile)
                    ok = syntaxError("syntax error: missing command");
                else
                    ok = false; // empty line, do nothing
            }
            else
                cmd.insertSimpleCommand(simple);
            break;
        }
    }

    if (ok && cmd._numberOfSimpleCommands > 0)
        cmd.execute(); // execute() ends with clear()
    else
    {
        destroySimple(simple); // on this path `simple` was never inserted
        cmd.clear();
    }
}

SimpleCommand::SimpleCommand()
{
    _numberOfAvailableArguments = 5;
    _numberOfArguments = 0;
    _arguments = (char **)malloc(_numberOfAvailableArguments * sizeof(char *));
}

void SimpleCommand::insertArgument(char *argument)
{
    if (_numberOfAvailableArguments == _numberOfArguments + 1)
    {
        _numberOfAvailableArguments *= 2;
        _arguments = (char **)realloc(_arguments,
                                      _numberOfAvailableArguments * sizeof(char *));
    }

    _arguments[_numberOfArguments] = argument;
    _arguments[_numberOfArguments + 1] = NULL;

    _numberOfArguments++;
}

Command::Command()
{
    _numberOfAvailableSimpleCommands = 1;
    _numberOfSimpleCommands = 0; // set and thennn call
    _simpleCommands = (SimpleCommand **)
        malloc(_numberOfAvailableSimpleCommands * sizeof(SimpleCommand *));
    _outFile = _inputFile = _errFile = 0;
    _background = _append = _out_error = 0; // initialize all flags
}

void Command::insertSimpleCommand(SimpleCommand *simpleCommand)
{
    if (_numberOfAvailableSimpleCommands == _numberOfSimpleCommands)
    {
        _numberOfAvailableSimpleCommands *= 2;
        _simpleCommands = (SimpleCommand **)realloc(_simpleCommands,
                                                    _numberOfAvailableSimpleCommands * sizeof(SimpleCommand *));
    }

    _simpleCommands[_numberOfSimpleCommands] = simpleCommand;
    _numberOfSimpleCommands++;
}

void Command::clear()
{
    for (int i = 0; i < _numberOfSimpleCommands; i++)
    {
        for (int j = 0; _simpleCommands[i] && j < _simpleCommands[i]->_numberOfArguments; j++)
        {
            free(_simpleCommands[i]->_arguments[j]);
        }

        free(_simpleCommands[i]->_arguments);
        delete _simpleCommands[i];
    }

    for (const auto &item : {_outFile, _inputFile, _errFile})
    {
        if (item)
        {
            free(item);
        }
    }

    _numberOfSimpleCommands = 0;
    _outFile = _inputFile = _errFile = 0;
    _background = _append = _out_error = 0; // reset all flags
}

void Command::print()
{
    printf("\n\n");
    printf("              COMMAND TABLE                \n");
    printf("\n");
    printf("  #   Simple Commands\n");
    printf("  --- ----------------------------------------------------------\n");

    for (int i = 0; i < _numberOfSimpleCommands; i++)
    {
        printf("  %-3d ", i);
        for (int j = 0; j < _simpleCommands[i]->_numberOfArguments; j++)
        {
            printf("\"%s\" \t", _simpleCommands[i]->_arguments[j]);
        }
    }

    printf("\n\n");
    printf("  Output       Input        Error        Err&Out       Background\n");
    printf("  ------------ ------------ ------------ ------------ ------------\n");
    printf("  %-12s %-12s %-12s %-12s %-12s\n", _outFile ? _outFile : "default",
           _inputFile ? _inputFile : "default", _errFile ? _errFile : "default", _out_error == 1 ? _errFile : "default", _background ? "YES" : "NO");
    printf("\n\n");
}

static const char *LOG_FILE = "shell.log";
static int logFd = -1;

// async-signal-safe: only write() and plain arithmetic
static void logChild(pid_t pid)
{
    if (logFd < 0)
        return;
    char digits[24];
    int d = 0;
    unsigned long v = (unsigned long)pid;
    do
    {
        digits[d++] = '0' + v % 10;
        v /= 10;
    } while (v);

    char line[64];
    int n = 0;
    for (const char *p = "Child terminated: pid "; *p; p++)
        line[n++] = *p;
    while (d)
        line[n++] = digits[--d];
    line[n++] = '\n';
    (void)!write(logFd, line, n);
}

static void onChild(int)
{
    int saved = errno; // don't clobber the interrupted code's errno
    int st;
    pid_t pid;
    while ((pid = waitpid(-1, &st, WNOHANG)) > 0)
        logChild(pid);
    errno = saved;
}

static void installSignals()
{
    logFd = open(LOG_FILE, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    signal(SIGINT, SIG_IGN); // Ctrl-C must not kill the shell
    struct sigaction sa;
    sa.sa_handler = onChild;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART | SA_NOCLDSTOP;
    sigaction(SIGCHLD, &sa, NULL);
}

// Open `file` and make it the target fd. Runs in the child only.
static void redirectFd(const char *file, int flags, int target)
{
    int fd = open(file, flags, 0666);
    if (fd < 0)
    {
        perror(file);
        _exit(1);
    }
    if (fd != target)
    {
        if (dup2(fd, target) < 0)
        {
            perror("dup2");
            _exit(1);
        }
        close(fd); // otherwise the exec'd program inherits a stray fd
    }
}

static void setupRedirects(const Command &c, bool first, bool last)
{
    if (first && c._inputFile)
        redirectFd(c._inputFile, O_RDONLY, STDIN_FILENO);
    else if (first && c._background)
        redirectFd("/dev/null", O_RDONLY, STDIN_FILENO);

    if (last && c._outFile)
    {
        int flags = O_WRONLY | O_CREAT | (c._append ? O_APPEND : O_TRUNC);
        redirectFd(c._outFile, flags, STDOUT_FILENO);
        if (c._out_error)
            dup2(STDOUT_FILENO, STDERR_FILENO);
    }

    if (last && c._errFile && !c._out_error)
        redirectFd(c._errFile, O_WRONLY | O_CREAT | O_TRUNC, STDERR_FILENO);
}

void Command::execute()
{
    if (_numberOfSimpleCommands == 0)
    {
        clear();
        return;
    }
    // print(); // debug
    fflush(stdout);

    if (_numberOfSimpleCommands == 1 && !_background)
    {
        char **a = _simpleCommands[0]->_arguments;
        if (strcmp(a[0], "exit") == 0)
        {
            clear();
            exit(0);
        }
        if (strcmp(a[0], "cd") == 0)
        {
            const char *dir = a[1] ? a[1] : getenv("HOME");
            if (!dir || chdir(dir) < 0)
                perror("cd");
            clear();
            return;
        }
    }

    int n = _numberOfSimpleCommands;
    int prevRead = -1; // read end of the previous pipe
    std::vector<pid_t> pids;

    for (int i = 0; i < n; i++)
    {
        int fds[2] = {-1, -1};
        if (i < n - 1 && pipe(fds) < 0)
        {
            perror("pipe");
            break;
        }

        char **args = _simpleCommands[i]->_arguments;
        pid_t pid = fork();
        if (pid < 0)
        {
            perror("fork");
            if (fds[0] != -1)
            {
                close(fds[0]);
                close(fds[1]);
            }
            break;
        }

        if (pid == 0) // CHILD
        {
            signal(SIGINT, SIG_DFL); // an ignored signal survives exec, so undo it
            if (_background)
                setpgid(0, 0); // own group: Ctrl-C won't hit background jobs
            if (prevRead != -1)
            {
                dup2(prevRead, STDIN_FILENO);
                close(prevRead);
            }
            if (fds[1] != -1)
            {
                dup2(fds[1], STDOUT_FILENO);
                close(fds[0]);
                close(fds[1]);
            }
            setupRedirects(*this, i == 0, i == n - 1);
            execvp(args[0], args);
            perror(args[0]);
            _exit(127);
        }

        // PARENT
        pids.push_back(pid);
        if (prevRead != -1)
            close(prevRead);
        if (fds[1] != -1)
        {
            close(fds[1]);
            prevRead = fds[0];
        }
    }
    if (prevRead != -1) // only left open if we broke out early
        close(prevRead);

    if (!_background)
    {
        for (pid_t p : pids)
        {
            pid_t r;
            while ((r = waitpid(p, NULL, 0)) < 0 && errno == EINTR)
                ;
            if (r > 0)
                logChild(p); // on ECHILD the SIGCHLD handler already reaped and logged it
        }
    }

    clear();
}

// ** AI GENERATED
static void printPrompt()
{
    char cwd[PATH_MAX];
    if (!getcwd(cwd, sizeof cwd))
        strcpy(cwd, "?");
    const char *home = getenv("HOME");
    size_t hl = home ? strlen(home) : 0;
    if (hl && strncmp(cwd, home, hl) == 0 && (cwd[hl] == '\0' || cwd[hl] == '/'))
        printf("myshell:~%s$ ", cwd + hl);
    else
        printf("myshell:%s$ ", cwd);
    fflush(stdout);
}
// **

void Command::prompt()
{
    std::string input;
    while (true)
    {
        printPrompt();
        if (!std::getline(std::cin, input)) // Ctrl+D or end of input
        {
            printf("\n");
            break;
        }
        std::vector<Token> tokens = tokenize(input);
        parse(tokens); // parse() calls execute() when valid
    }
}

Command Command::_currentCommand;
SimpleCommand *Command::_currentSimpleCommand;

int main()
{
    installSignals();
    Command::_currentCommand.prompt();
    return 0;
}