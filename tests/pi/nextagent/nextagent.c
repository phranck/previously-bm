/**
 * @file nextagent.c
 * @brief The test agent inside NeXTSTEP 3.3: runs the Mac's commands and
 *        moves files for the Pi tests (`tests/pi/nextagent.py`).
 *
 * It connects to the Mac's broker at the address and port it is started
 * with, says hello, and then answers one request after the other until the
 * connection ends. It then connects again, and while the Mac is not there it
 * tries again every `RETRY_SECONDS`, so it can start from `/etc/rc.local`
 * before the network runs and outlive the Mac's broker.
 *
 * Every request and answer is one line of words separated by single spaces,
 * ended by a newline, and followed by the bytes its numbers announce:
 *
 *     hello nextagent VERSION HOSTNAME                 the agent, on connecting
 *     exec SECONDS LENGTH | COMMAND                    runs `/bin/sh -c COMMAND`
 *       exec STATUS SIGNAL TIMED_OUT REAL_MS USER_MS SYSTEM_MS OUT_LENGTH ERR_LENGTH | OUT ERR
 *     put MODE PATH_LENGTH DATA_LENGTH | PATH DATA      writes a file, MODE in octal
 *       put DATA_LENGTH
 *     append MODE PATH_LENGTH DATA_LENGTH | PATH DATA   adds to a file's end
 *       append DATA_LENGTH
 *     get PATH_LENGTH | PATH                            reads a file
 *       get DATA_LENGTH | DATA
 *     time                                             the NeXT's clock
 *       time SECONDS MICROSECONDS
 *     error ERRNO LENGTH | MESSAGE                     what a request that failed gets
 *
 * The Mac sends a large file as one `put` and then `append`s, each waiting
 * for its answer, because the Pi's network takes whatever the Mac sends
 * before the NeXT has read it (#589).
 *
 * Build on the NeXT with `cc -O -o nextagent nextagent.c`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include <libc.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>

/** The protocol's version in the hello line: `1`. The broker refuses an
 *  agent with another one. */
#define PROTOCOL_VERSION 1
/** How long the agent waits before it connects again after a failed
 *  connect or an ended connection: `5` seconds. */
#define RETRY_SECONDS 5
/** The longest request or answer line: `256` bytes, newline included. A
 *  longer request line ends the connection. */
#define LINE_BYTES 256
/** The most words a request line holds: `8`. */
#define MAX_WORDS 8
/** The bytes moved through the agent's buffer at a time: `8192`. */
#define CHUNK_BYTES 8192
/** The longest path a `put` or `get` names: `1024` bytes, as `MAXPATHLEN`
 *  on NeXTSTEP. */
#define PATH_BYTES 1024
/** The longest command an `exec` runs: `65536` bytes. */
#define COMMAND_BYTES 65536
/** The most output an `exec` keeps of each of its standard output and its
 *  standard error: `8388608` bytes (8 MiB). What comes after it is read and
 *  dropped, so the command never blocks; a `get` moves anything larger. */
#define OUTPUT_LIMIT_BYTES 8388608
/** How long an `exec` whose time limit passed gets, after its process group
 *  was killed, until its pipes have closed: `5` seconds. */
#define DRAIN_SECONDS 5
/** Milliseconds in a second and microseconds in a millisecond: `1000`. */
#define THOUSAND 1000
/** Microseconds in a second: `1000000`. */
#define MILLION 1000000
/** The base of the mode a `put` names: `8`, octal as `chmod` takes it. */
#define OCTAL 8
/** The base of every other number in a line: `10`. */
#define DECIMAL 10
/** A pipe's ends, as `pipe()` fills them: reading `0`, writing `1`. */
#define PIPE_READ 0
#define PIPE_WRITE 1
/** The standard descriptors a command's child gets: input `0`, output `1`,
 *  error `2`. */
#define STDIN_FD 0
#define STDOUT_FD 1
#define STDERR_FD 2
/** What a call that fails returns: `-1`. */
#define FAILED (-1)
/** The shell an `exec` runs its command with. */
#define SHELL_PATH "/bin/sh"
/** Where a command's child reads from: nothing. */
#define NULL_DEVICE "/dev/null"
/** The exit status of a child whose shell could not be started: `127`, as
 *  the shell's own for a command it cannot find. */
#define EXEC_FAILED_STATUS 127

/** Bytes collected from one of a command's pipes. */
struct output {
    /** The bytes kept, `NULL` until the first arrive. */
    char *bytes;
    /** How many are kept, `0` to `OUTPUT_LIMIT_BYTES`. */
    long length;
    /** How many `bytes` holds, `0` until the first arrive. */
    long room;
    /** The pipe's descriptor while it is open, `FAILED` once it closed. */
    int fd;
};

/**
 * @brief Writes all of a buffer to a descriptor.
 * @param fd The descriptor.
 * @param data The bytes.
 * @param length How many, `0` or more.
 * @return `0`, or `FAILED` once a write fails.
 */
static int write_all(int fd, const char *data, long length)
{
    long done = 0;
    while (done < length) {
        int wrote = write(fd, data + done, (int)(length - done));
        if (wrote <= 0) {
            if (wrote < 0 && errno == EINTR) {
                continue;
            }
            return FAILED;
        }
        done += wrote;
    }
    return 0;
}

/**
 * @brief Reads exactly as many bytes as asked for.
 * @param fd The descriptor.
 * @param data Where they go.
 * @param length How many, `0` or more.
 * @return `0`, or `FAILED` once a read fails or the connection ends.
 */
static int read_all(int fd, char *data, long length)
{
    long done = 0;
    while (done < length) {
        int got = read(fd, data + done, (int)(length - done));
        if (got <= 0) {
            if (got < 0 && errno == EINTR) {
                continue;
            }
            return FAILED;
        }
        done += got;
    }
    return 0;
}

/**
 * @brief Reads one line, a byte at a time so nothing after it is taken.
 * @param fd The connection.
 * @param line Where it goes, `LINE_BYTES` long; it ends without the newline.
 * @return `0`, or `FAILED` when the connection ends or the line is too long.
 */
static int read_line(int fd, char *line)
{
    int length = 0;
    for (;;) {
        char byte = 0;
        if (read_all(fd, &byte, 1) != 0) {
            return FAILED;
        }
        if (byte == '\n') {
            line[length] = '\0';
            return 0;
        }
        if (length == LINE_BYTES - 1) {
            return FAILED;
        }
        line[length++] = byte;
    }
}

/**
 * @brief Splits a line into its words, in place.
 * @param line The line; each space becomes a `NUL`.
 * @param words Where the words go, `MAX_WORDS` of them.
 * @return How many words there are, `0` to `MAX_WORDS`; words beyond are
 *         left out.
 */
static int split_words(char *line, char **words)
{
    int count = 0;
    char *word = strtok(line, " ");
    while (word != NULL && count < MAX_WORDS) {
        words[count++] = word;
        word = strtok(NULL, " ");
    }
    return count;
}

/**
 * @brief Answers a request that failed.
 * @param fd The connection.
 * @param error The `errno` value that says why.
 * @param message What failed, in words.
 * @return `0`, or `FAILED` when the connection broke.
 */
static int send_error(int fd, int error, const char *message)
{
    char line[LINE_BYTES];
    sprintf(line, "error %d %d\n", error, (int)strlen(message));
    if (write_all(fd, line, (long)strlen(line)) != 0) {
        return FAILED;
    }
    return write_all(fd, message, (long)strlen(message));
}

/**
 * @brief Reads a request's bytes, refusing a length outside its limit.
 * @param fd The connection.
 * @param length How many follow, as the request line said.
 * @param limit The most that fit, the room's size less one for the `NUL`.
 * @param room Where they go; they end with a `NUL`.
 * @return `0`, or `FAILED` when the length is out of bounds or the
 *         connection ended, after which the connection is not usable.
 */
static int read_text(int fd, long length, long limit, char *room)
{
    if (length < 0 || length > limit) {
        return FAILED;
    }
    if (read_all(fd, room, length) != 0) {
        return FAILED;
    }
    room[length] = '\0';
    return 0;
}

/**
 * @brief Takes what one of a command's pipes has ready, keeping up to
 *        `OUTPUT_LIMIT_BYTES` and dropping the rest.
 * @param output The pipe and what it gave so far; its `fd` becomes `FAILED`
 *        once the pipe has closed.
 */
static void take_output(struct output *output)
{
    char chunk[CHUNK_BYTES];
    int got = read(output->fd, chunk, sizeof chunk);
    if (got < 0 && errno == EINTR) {
        return;
    }
    if (got <= 0) {
        close(output->fd);
        output->fd = FAILED;
        return;
    }
    if (output->length + got > OUTPUT_LIMIT_BYTES) {
        got = (int)(OUTPUT_LIMIT_BYTES - output->length);
    }
    if (got <= 0) {
        return;
    }
    if (output->length + got > output->room) {
        long room = output->room == 0 ? CHUNK_BYTES : output->room * 2;
        char *grown = NULL;
        while (room < output->length + got) {
            room *= 2;
        }
        grown = output->bytes == NULL ? malloc(room) : realloc(output->bytes, room);
        if (grown == NULL) {
            return;  /* dropped, as beyond the limit */
        }
        output->bytes = grown;
        output->room = room;
    }
    memcpy(output->bytes + output->length, chunk, got);
    output->length += got;
}

/**
 * @brief Milliseconds between two times.
 * @param from The earlier time.
 * @param to The later time.
 * @return The difference, rounded down.
 */
static long milliseconds_between(const struct timeval *from, const struct timeval *to)
{
    return (to->tv_sec - from->tv_sec) * THOUSAND + (to->tv_usec - from->tv_usec) / THOUSAND;
}

/**
 * @brief Milliseconds a `timeval` of CPU time holds.
 * @param time The time.
 * @return It, rounded down.
 */
static long milliseconds_of(const struct timeval *time)
{
    return time->tv_sec * THOUSAND + time->tv_usec / THOUSAND;
}

/**
 * @brief Starts a command in its own process group, its output and error on
 *        two pipes and its input on `/dev/null`.
 * @param command The command for `/bin/sh -c`.
 * @param out_fd Where the reading end of its output's pipe goes.
 * @param err_fd Where the reading end of its error's pipe goes.
 * @return The child's process id, or `FAILED` with `errno` set.
 */
static int start_command(const char *command, int *out_fd, int *err_fd)
{
    int out_pipe[2];
    int err_pipe[2];
    int pid = 0;
    if (pipe(out_pipe) != 0) {
        return FAILED;
    }
    if (pipe(err_pipe) != 0) {
        close(out_pipe[PIPE_READ]);
        close(out_pipe[PIPE_WRITE]);
        return FAILED;
    }
    pid = fork();
    if (pid == 0) {
        int input = open(NULL_DEVICE, O_RDONLY, 0);
        setpgrp(0, getpid());
        signal(SIGPIPE, SIG_DFL);
        dup2(input, STDIN_FD);
        dup2(out_pipe[PIPE_WRITE], STDOUT_FD);
        dup2(err_pipe[PIPE_WRITE], STDERR_FD);
        close(input);
        close(out_pipe[PIPE_READ]);
        close(out_pipe[PIPE_WRITE]);
        close(err_pipe[PIPE_READ]);
        close(err_pipe[PIPE_WRITE]);
        execl(SHELL_PATH, "sh", "-c", command, (char *)NULL);
        _exit(EXEC_FAILED_STATUS);
    }
    close(out_pipe[PIPE_WRITE]);
    close(err_pipe[PIPE_WRITE]);
    if (pid < 0) {
        close(out_pipe[PIPE_READ]);
        close(err_pipe[PIPE_READ]);
        return FAILED;
    }
    *out_fd = out_pipe[PIPE_READ];
    *err_fd = err_pipe[PIPE_READ];
    return pid;
}

/**
 * @brief Collects a command's output and error until both pipes close, and
 *        kills its process group once its time limit has passed.
 * @param pid The command's child, the leader of its process group.
 * @param seconds Its time limit, `0` for none.
 * @param out Its output's pipe and what it gave.
 * @param err Its error's pipe and what it gave.
 * @return `1` if the time limit passed and the group was killed, `0` if not.
 */
static int collect_output(int pid, long seconds, struct output *out, struct output *err)
{
    struct timeval deadline;
    int timed_out = 0;
    gettimeofday(&deadline, NULL);
    deadline.tv_sec += seconds;
    while (out->fd != FAILED || err->fd != FAILED) {
        fd_set readable;
        struct timeval now;
        struct timeval wait;
        struct timeval *limit = NULL;
        int highest = out->fd > err->fd ? out->fd : err->fd;
        int ready = 0;
        FD_ZERO(&readable);
        if (out->fd != FAILED) {
            FD_SET(out->fd, &readable);
        }
        if (err->fd != FAILED) {
            FD_SET(err->fd, &readable);
        }
        if (seconds > 0) {
            long left = 0;
            gettimeofday(&now, NULL);
            left = milliseconds_between(&now, &deadline);
            if (left <= 0) {
                if (timed_out) {
                    break;  /* its pipes stay open past the drain: left open */
                }
                killpg(pid, SIGKILL);
                timed_out = 1;
                deadline = now;
                deadline.tv_sec += DRAIN_SECONDS;
                continue;
            }
            wait.tv_sec = left / THOUSAND;
            wait.tv_usec = (left % THOUSAND) * THOUSAND;
            limit = &wait;
        }
        ready = select(highest + 1, &readable, NULL, NULL, limit);
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if (out->fd != FAILED && FD_ISSET(out->fd, &readable)) {
            take_output(out);
        }
        if (err->fd != FAILED && FD_ISSET(err->fd, &readable)) {
            take_output(err);
        }
    }
    if (out->fd != FAILED) {
        close(out->fd);
    }
    if (err->fd != FAILED) {
        close(err->fd);
    }
    return timed_out;
}

/**
 * @brief Answers `exec SECONDS LENGTH`: runs the command that follows and
 *        sends its exit, times, output and error.
 * @param fd The connection.
 * @param words The request's words.
 * @param count How many.
 * @return `0`, or `FAILED` when the connection broke.
 */
static int serve_exec(int fd, char **words, int count)
{
    static char command[COMMAND_BYTES + 1];
    struct output out;
    struct output err;
    struct timeval begin;
    struct timeval end;
    struct rusage usage;
    union wait status;
    char line[LINE_BYTES];
    long seconds = 0;
    int pid = 0;
    int timed_out = 0;
    int waited = 0;
    if (count != 3) {
        return FAILED;
    }
    seconds = strtol(words[1], NULL, DECIMAL);
    if (read_text(fd, strtol(words[2], NULL, DECIMAL), COMMAND_BYTES, command) != 0) {
        return FAILED;
    }
    memset(&out, 0, sizeof out);
    memset(&err, 0, sizeof err);
    memset(&usage, 0, sizeof usage);
    gettimeofday(&begin, NULL);
    pid = start_command(command, &out.fd, &err.fd);
    if (pid == FAILED) {
        return send_error(fd, errno, "the command could not be started");
    }
    timed_out = collect_output(pid, seconds, &out, &err);
    do {
        waited = wait4(pid, &status, 0, &usage);
    } while (waited < 0 && errno == EINTR);
    gettimeofday(&end, NULL);
    sprintf(line, "exec %d %d %d %ld %ld %ld %ld %ld\n", (int)status.w_retcode, (int)status.w_termsig, timed_out,
            milliseconds_between(&begin, &end), milliseconds_of(&usage.ru_utime), milliseconds_of(&usage.ru_stime),
            out.length, err.length);
    waited = write_all(fd, line, (long)strlen(line)) == 0 && write_all(fd, out.bytes, out.length) == 0 &&
             write_all(fd, err.bytes, err.length) == 0;
    free(out.bytes);
    free(err.bytes);
    return waited ? 0 : FAILED;
}

/**
 * @brief Answers `put MODE PATH_LENGTH DATA_LENGTH` and `append MODE
 *        PATH_LENGTH DATA_LENGTH`: writes the data that follows the path to
 *        it, replacing what was there or after it.
 * @param fd The connection.
 * @param words The request's words.
 * @param count How many.
 * @param placement `O_TRUNC` for `put`, which replaces the file, or
 *        `O_APPEND` for `append`, which adds to its end; either creates it.
 * @return `0`, or `FAILED` when the connection broke.
 */
static int serve_put(int fd, char **words, int count, int placement)
{
    char path[PATH_BYTES + 1];
    char chunk[CHUNK_BYTES];
    char line[LINE_BYTES];
    long length = 0;
    long done = 0;
    int file = 0;
    int error = 0;
    if (count != 4) {
        return FAILED;
    }
    length = strtol(words[3], NULL, DECIMAL);
    if (read_text(fd, strtol(words[2], NULL, DECIMAL), PATH_BYTES, path) != 0 || length < 0) {
        return FAILED;
    }
    file = open(path, O_WRONLY | O_CREAT | placement, (int)strtol(words[1], NULL, OCTAL));
    if (file < 0) {
        error = errno;
    }
    /* The data is read whatever happens to the file, so the next request
       starts where it should. */
    while (done < length) {
        long part = length - done < CHUNK_BYTES ? length - done : CHUNK_BYTES;
        if (read_all(fd, chunk, part) != 0) {
            if (file >= 0) {
                close(file);
            }
            return FAILED;
        }
        if (file >= 0 && error == 0 && write_all(file, chunk, part) != 0) {
            error = errno;
        }
        done += part;
    }
    if (file >= 0) {
        fchmod(file, (int)strtol(words[1], NULL, OCTAL));
        if (close(file) != 0 && error == 0) {
            error = errno;
        }
    }
    if (error != 0) {
        return send_error(fd, error, strerror(error));
    }
    sprintf(line, "%s %ld\n", words[0], length);
    return write_all(fd, line, (long)strlen(line));
}

/**
 * @brief Answers `get PATH_LENGTH`: sends the file the path that follows
 *        names.
 * @param fd The connection.
 * @param words The request's words.
 * @param count How many.
 * @return `0`, or `FAILED` when the connection broke.
 */
static int serve_get(int fd, char **words, int count)
{
    char path[PATH_BYTES + 1];
    char chunk[CHUNK_BYTES];
    char line[LINE_BYTES];
    struct stat info;
    long done = 0;
    int file = 0;
    if (count != 2) {
        return FAILED;
    }
    if (read_text(fd, strtol(words[1], NULL, DECIMAL), PATH_BYTES, path) != 0) {
        return FAILED;
    }
    file = open(path, O_RDONLY, 0);
    if (file < 0 || fstat(file, &info) != 0) {
        int error = errno;
        if (file >= 0) {
            close(file);
        }
        return send_error(fd, error, strerror(error));
    }
    sprintf(line, "get %ld\n", (long)info.st_size);
    if (write_all(fd, line, (long)strlen(line)) != 0) {
        close(file);
        return FAILED;
    }
    /* The length is promised, so a file that shrinks meanwhile is padded with
       zeros and one that grows is cut. */
    while (done < (long)info.st_size) {
        long part = (long)info.st_size - done < CHUNK_BYTES ? (long)info.st_size - done : CHUNK_BYTES;
        int got = read(file, chunk, (int)part);
        if (got <= 0) {
            memset(chunk, 0, sizeof chunk);
            got = (int)part;
        }
        if (write_all(fd, chunk, got) != 0) {
            close(file);
            return FAILED;
        }
        done += got;
    }
    close(file);
    return 0;
}

/**
 * @brief Answers `time` with the NeXT's clock.
 * @param fd The connection.
 * @return `0`, or `FAILED` when the connection broke.
 */
static int serve_time(int fd)
{
    struct timeval now;
    char line[LINE_BYTES];
    gettimeofday(&now, NULL);
    sprintf(line, "time %ld %ld\n", (long)now.tv_sec, (long)now.tv_usec);
    return write_all(fd, line, (long)strlen(line));
}

/**
 * @brief Answers requests until the connection ends or breaks.
 * @param fd The connection.
 */
static void serve(int fd)
{
    char line[LINE_BYTES];
    char *words[MAX_WORDS];
    for (;;) {
        int count = 0;
        int result = 0;
        if (read_line(fd, line) != 0) {
            return;
        }
        count = split_words(line, words);
        if (count == 0) {
            return;
        }
        if (strcmp(words[0], "exec") == 0) {
            result = serve_exec(fd, words, count);
        } else if (strcmp(words[0], "put") == 0) {
            result = serve_put(fd, words, count, O_TRUNC);
        } else if (strcmp(words[0], "append") == 0) {
            result = serve_put(fd, words, count, O_APPEND);
        } else if (strcmp(words[0], "get") == 0) {
            result = serve_get(fd, words, count);
        } else if (strcmp(words[0], "time") == 0 && count == 1) {
            result = serve_time(fd);
        } else {
            return;  /* a request it does not know: the stream is lost */
        }
        if (result != 0) {
            return;
        }
    }
}

/**
 * @brief Connects to the broker.
 * @param address The Mac's IPv4 address, dotted; not `const`, because
 *        NeXTSTEP's `inet_addr` takes a `char *`.
 * @param port The broker's port.
 * @return The connection, or `FAILED`.
 */
static int connect_to(char *address, int port)
{
    struct sockaddr_in broker;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        return FAILED;
    }
    memset(&broker, 0, sizeof broker);
    broker.sin_family = AF_INET;
    broker.sin_addr.s_addr = inet_addr(address);
    broker.sin_port = htons((unsigned short)port);
    if (connect(fd, (struct sockaddr *)&broker, sizeof broker) != 0) {
        close(fd);
        return FAILED;
    }
    return fd;
}

/**
 * @brief Connects to the broker again and again and serves each connection.
 * @param argc `3`.
 * @param argv The program, the Mac's address and the broker's port.
 * @return `1` for wrong arguments; otherwise it never returns.
 */
int main(int argc, char **argv)
{
    char host[LINE_BYTES / 2];
    char hello[LINE_BYTES];
    int port = 0;
    if (argc != 3) {
        fprintf(stderr, "usage: nextagent MAC_ADDRESS PORT\n");
        return 1;
    }
    port = (int)strtol(argv[2], NULL, DECIMAL);
    signal(SIGPIPE, SIG_IGN);
    if (gethostname(host, sizeof host) != 0) {
        strcpy(host, "unknown");
    }
    host[sizeof host - 1] = '\0';
    sprintf(hello, "hello nextagent %d %s\n", PROTOCOL_VERSION, host);
    for (;;) {
        int fd = connect_to(argv[1], port);
        if (fd >= 0) {
            if (write_all(fd, hello, (long)strlen(hello)) == 0) {
                serve(fd);
            }
            close(fd);
        }
        sleep(RETRY_SECONDS);
    }
}
