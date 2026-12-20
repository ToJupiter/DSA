/*
 * test_runner.c - compile and run a C/C++ solution against multi-case input.
 *
 * Usage:
 *   test_runner path/to/solution.c
 *   test_runner path/to/solution.cpp
 *
 * For CSES/1068.cpp, the input file is CSES/test/1068.txt.
 * Separate multiple test cases in that file with a line containing exactly:
 *
 *   ===
 *
 * Outputs for the test cases are printed to stdout, separated by the same
 * line. The test/ folder is created automatically if it does not exist.
 *
 * Build:
 *   gcc -std=c11 -O2 test_runner.c -o test_runner
 */

#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#define PATH_SEP "\\"
#define EXE_EXT ".exe"
#else
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#define PATH_SEP "/"
#define EXE_EXT ".bin"
#endif

#define CASE_SEPARATOR "==="
#define MAX_PATH_LEN 4096

static char lower_ascii(char c) {
    if (c >= 'A' && c <= 'Z') {
        return (char)(c - 'A' + 'a');
    }
    return c;
}

static int has_extension_ci(const char *name, const char *ext) {
    size_t name_len = strlen(name);
    size_t ext_len = strlen(ext);
    size_t i;

    if (name_len < ext_len) {
        return 0;
    }
    name += name_len - ext_len;
    for (i = 0; i < ext_len; ++i) {
        if (lower_ascii(name[i]) != lower_ascii(ext[i])) {
            return 0;
        }
    }
    return 1;
}

static const char *base_name(const char *path) {
    const char *name = path;
    const char *p;

    for (p = path; *p != '\0'; ++p) {
        if (*p == '/' || *p == '\\') {
            name = p + 1;
        }
    }
    return name;
}

static int get_directory(const char *path, char *out, size_t out_size) {
    const char *last_sep = NULL;
    const char *p;
    size_t len;

    for (p = path; *p != '\0'; ++p) {
        if (*p == '/' || *p == '\\') {
            last_sep = p;
        }
    }

    if (last_sep == NULL) {
        if (out_size < 2) {
            return 0;
        }
        strcpy(out, ".");
        return 1;
    }

    len = (size_t)(last_sep - path);
    while (len > 1 && (path[len - 1] == '/' || path[len - 1] == '\\')) {
        --len;
    }

    if (len == 0) {
        if (out_size < 2) {
            return 0;
        }
        out[0] = path[0];
        out[1] = '\0';
        return 1;
    }

    if (len >= out_size) {
        return 0;
    }
    memcpy(out, path, len);
    out[len] = '\0';
    return 1;
}

static int join_path(const char *dir, const char *name, char *out, size_t out_size) {
    size_t dir_len = strlen(dir);
    int need_sep = dir_len > 0 &&
                   dir[dir_len - 1] != '/' &&
                   dir[dir_len - 1] != '\\';
    int written = snprintf(out, out_size, "%s%s%s",
                           dir, need_sep ? PATH_SEP : "", name);

    return written >= 0 && (size_t)written < out_size;
}

static int make_directory(const char *path) {
#ifdef _WIN32
    if (_mkdir(path) == 0) {
        return 1;
    }
#else
    if (mkdir(path, 0777) == 0) {
        return 1;
    }
#endif
    return errno == EEXIST;
}

static int file_exists(const char *path) {
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        return 0;
    }
    fclose(file);
    return 1;
}

static char *read_file(const char *path, size_t *length) {
    FILE *file = fopen(path, "rb");
    char *data;
    size_t size = 0;
    size_t capacity = 4096;

    if (file == NULL) {
        return NULL;
    }

    data = malloc(capacity);
    if (data == NULL) {
        fclose(file);
        return NULL;
    }

    for (;;) {
        size_t count;

        if (size == capacity) {
            char *grown;
            if (capacity > (size_t)-1 / 2) {
                free(data);
                fclose(file);
                return NULL;
            }
            capacity *= 2;
            grown = realloc(data, capacity);
            if (grown == NULL) {
                free(data);
                fclose(file);
                return NULL;
            }
            data = grown;
        }

        count = fread(data + size, 1, capacity - size, file);
        size += count;
        if (count == 0) {
            if (ferror(file)) {
                free(data);
                fclose(file);
                return NULL;
            }
            break;
        }
    }

    fclose(file);
    *length = size;
    return data;
}

static int write_file(const char *path, const char *data, size_t length) {
    FILE *file = fopen(path, "wb");

    if (file == NULL) {
        return 0;
    }
    if (length > 0 && fwrite(data, 1, length, file) != length) {
        fclose(file);
        return 0;
    }
    return fclose(file) == 0;
}

static char *quote_argument(const char *argument) {
#ifdef _WIN32
    size_t length = strlen(argument);
    char *quoted = malloc(length + 3);

    if (quoted == NULL) {
        return NULL;
    }
    quoted[0] = '"';
    memcpy(quoted + 1, argument, length);
    quoted[length + 1] = '"';
    quoted[length + 2] = '\0';
    return quoted;
#else
    size_t length = strlen(argument);
    size_t extra = 0;
    size_t i;
    char *quoted;
    char *out;

    for (i = 0; i < length; ++i) {
        if (argument[i] == '\'') {
            extra += 3;
        }
    }

    quoted = malloc(length + extra + 3);
    if (quoted == NULL) {
        return NULL;
    }

    out = quoted;
    *out++ = '\'';
    for (i = 0; i < length; ++i) {
        if (argument[i] == '\'') {
            memcpy(out, "'\\''", 4);
            out += 4;
        } else {
            *out++ = argument[i];
        }
    }
    *out++ = '\'';
    *out = '\0';
    return quoted;
#endif
}

static int command_succeeded(int status) {
#ifdef _WIN32
    return status == 0;
#else
    return status != -1 && WIFEXITED(status) && WEXITSTATUS(status) == 0;
#endif
}

static int compile_source(const char *source_path, const char *exe_path, int is_cpp) {
    char *quoted_source = quote_argument(source_path);
    char *quoted_exe = quote_argument(exe_path);
    const char *compiler = is_cpp ? "g++" : "gcc";
    const char *std_flag = is_cpp ? "-std=gnu++17" : "-std=gnu11";
    const char *libs = is_cpp ? "" : " -lm";
    size_t command_size;
    char *command;
    int status;

    if (quoted_source == NULL || quoted_exe == NULL) {
        free(quoted_source);
        free(quoted_exe);
        return 0;
    }

    command_size = strlen(compiler) + strlen(std_flag) + strlen(quoted_source) +
                   strlen(quoted_exe) + strlen(libs) + 32;
    command = malloc(command_size);
    if (command == NULL) {
        free(quoted_source);
        free(quoted_exe);
        return 0;
    }

    snprintf(command, command_size, "%s -O2 %s -o %s %s%s",
             compiler, std_flag, quoted_exe, quoted_source, libs);

    status = system(command);
    free(command);
    free(quoted_source);
    free(quoted_exe);
    return command_succeeded(status);
}

static int run_program(const char *exe_path, const char *input_path,
                       const char *output_path) {
    char *quoted_exe = quote_argument(exe_path);
    char *quoted_input = quote_argument(input_path);
    char *quoted_output = quote_argument(output_path);
    size_t command_size;
    char *command;
    int status;

    if (quoted_exe == NULL || quoted_input == NULL || quoted_output == NULL) {
        free(quoted_exe);
        free(quoted_input);
        free(quoted_output);
        return -1;
    }

    command_size = strlen(quoted_exe) + strlen(quoted_input) +
                   strlen(quoted_output) + 16;
    command = malloc(command_size);
    if (command == NULL) {
        free(quoted_exe);
        free(quoted_input);
        free(quoted_output);
        return -1;
    }

    snprintf(command, command_size, "%s < %s > %s",
             quoted_exe, quoted_input, quoted_output);

    status = system(command);
    free(command);
    free(quoted_exe);
    free(quoted_input);
    free(quoted_output);
    return status;
}

static int execute_case(const char *exe_path,
                        const char *tmp_input_path,
                        const char *tmp_output_path,
                        const char *case_data,
                        size_t case_length,
                        int *case_count,
                        int *last_printed) {
    FILE *output;
    int status;
    int ch;

    if (*case_count > 0) {
        if (*last_printed != '\n' && *last_printed != EOF) {
            putchar('\n');
        }
        printf("%s\n", CASE_SEPARATOR);
        *last_printed = '\n';
    }

    if (!write_file(tmp_input_path, case_data, case_length)) {
        fprintf(stderr, "Cannot write temporary input file: %s\n", tmp_input_path);
        return 0;
    }

    status = run_program(exe_path, tmp_input_path, tmp_output_path);
    if (status == -1) {
        fprintf(stderr, "Cannot run test program: %s\n", exe_path);
        return 0;
    }

    output = fopen(tmp_output_path, "rb");
    if (output == NULL) {
        fprintf(stderr, "Cannot read temporary output file: %s\n", tmp_output_path);
        return 0;
    }

    while ((ch = fgetc(output)) != EOF) {
        putchar(ch);
        *last_printed = ch;
    }
    fclose(output);

    if (!command_succeeded(status)) {
        fprintf(stderr, "\n[test_runner] test program exited with an error.\n");
    }

    ++*case_count;
    return 1;
}

int main(int argc, char **argv) {
    const char *source_path;
    const char *name;
    const char *dot;
    char base[MAX_PATH_LEN];
    char code_dir[MAX_PATH_LEN];
    char test_dir[MAX_PATH_LEN];
    char input_name[MAX_PATH_LEN];
    char exe_name[MAX_PATH_LEN];
    char tmp_input_name[MAX_PATH_LEN];
    char tmp_output_name[MAX_PATH_LEN];
    char input_path[MAX_PATH_LEN];
    char exe_path[MAX_PATH_LEN];
    char tmp_input_path[MAX_PATH_LEN];
    char tmp_output_path[MAX_PATH_LEN];
    char *data;
    size_t data_length = 0;
    size_t base_length;
    size_t pos = 0;
    size_t case_start = 0;
    int is_cpp;
    int case_count = 0;
    int last_printed = EOF;
    int failed = 0;
    int ch;
    int written;

    if (argc != 2) {
        fprintf(stderr, "Usage: %s path/to/solution.c|solution.cpp\n", argv[0]);
        return 1;
    }

    source_path = argv[1];

    if (!file_exists(source_path)) {
        fprintf(stderr, "Source file not found: %s\n", source_path);
        return 1;
    }

    if (has_extension_ci(source_path, ".c")) {
        is_cpp = 0;
    } else if (has_extension_ci(source_path, ".cpp") ||
               has_extension_ci(source_path, ".cc") ||
               has_extension_ci(source_path, ".cxx") ||
               has_extension_ci(source_path, ".c++")) {
        is_cpp = 1;
    } else {
        fprintf(stderr, "Unsupported source extension (expected .c or .cpp).\n");
        return 1;
    }

    name = base_name(source_path);
    dot = strrchr(name, '.');
    base_length = dot == NULL ? strlen(name) : (size_t)(dot - name);
    if (base_length == 0 || base_length >= sizeof(base)) {
        fprintf(stderr, "Invalid source file name: %s\n", source_path);
        return 1;
    }
    memcpy(base, name, base_length);
    base[base_length] = '\0';

    if (!get_directory(source_path, code_dir, sizeof(code_dir)) ||
        !join_path(code_dir, "test", test_dir, sizeof(test_dir))) {
        fprintf(stderr, "Path is too long.\n");
        return 1;
    }

    written = snprintf(input_name, sizeof(input_name), "%s.txt", base);
    if (written < 0 || (size_t)written >= sizeof(input_name)) {
        fprintf(stderr, "Path is too long.\n");
        return 1;
    }
    written = snprintf(exe_name, sizeof(exe_name), "%s%s", base, EXE_EXT);
    if (written < 0 || (size_t)written >= sizeof(exe_name)) {
        fprintf(stderr, "Path is too long.\n");
        return 1;
    }
    written = snprintf(tmp_input_name, sizeof(tmp_input_name), "%s.case.in.tmp", base);
    if (written < 0 || (size_t)written >= sizeof(tmp_input_name)) {
        fprintf(stderr, "Path is too long.\n");
        return 1;
    }
    written = snprintf(tmp_output_name, sizeof(tmp_output_name), "%s.case.out.tmp", base);
    if (written < 0 || (size_t)written >= sizeof(tmp_output_name)) {
        fprintf(stderr, "Path is too long.\n");
        return 1;
    }

    if (!join_path(test_dir, input_name, input_path, sizeof(input_path)) ||
        !join_path(test_dir, exe_name, exe_path, sizeof(exe_path)) ||
        !join_path(test_dir, tmp_input_name, tmp_input_path, sizeof(tmp_input_path)) ||
        !join_path(test_dir, tmp_output_name, tmp_output_path, sizeof(tmp_output_path))) {
        fprintf(stderr, "Path is too long.\n");
        return 1;
    }

    if (!make_directory(test_dir)) {
        fprintf(stderr, "Cannot create test folder: %s\n", test_dir);
        return 1;
    }

    if (file_exists(input_path)) {
        printf("Using existing input file: %s\n", input_path);
    } else {
        FILE *file = fopen(input_path, "w");
        if (file == NULL) {
            fprintf(stderr, "Cannot create input file: %s\n", input_path);
            return 1;
        }
        fclose(file);
        printf("Created input file: %s\n", input_path);
    }

    printf("Separate test cases with a line containing exactly: %s\n",
           CASE_SEPARATOR);
    printf("Copy the input into the file, then press Enter to run...");
    fflush(stdout);
    while ((ch = getchar()) != '\n' && ch != EOF) {
    }
    printf("\n");

    if (!compile_source(source_path, exe_path, is_cpp)) {
        fprintf(stderr, "Compilation failed: %s\n", source_path);
        remove(exe_path);
        return 1;
    }

    data = read_file(input_path, &data_length);
    if (data == NULL) {
        fprintf(stderr, "Cannot read input file: %s\n", input_path);
        remove(exe_path);
        return 1;
    }

    while (pos < data_length) {
        size_t line_start = pos;
        size_t line_content_end;
        size_t line_length;

        while (pos < data_length && data[pos] != '\n') {
            ++pos;
        }
        line_content_end = pos;
        if (pos < data_length && data[pos] == '\n') {
            ++pos;
        }
        if (line_content_end > line_start &&
            data[line_content_end - 1] == '\r') {
            --line_content_end;
        }

        line_length = line_content_end - line_start;
        if (line_length == strlen(CASE_SEPARATOR) &&
            memcmp(data + line_start, CASE_SEPARATOR, line_length) == 0) {
            size_t case_length = line_start - case_start;
            if (case_length > 0) {
                if (!execute_case(exe_path, tmp_input_path, tmp_output_path,
                                  data + case_start, case_length,
                                  &case_count, &last_printed)) {
                    failed = 1;
                    break;
                }
            }
            case_start = pos;
        }
    }

    if (!failed) {
        size_t case_length = data_length - case_start;
        if (case_length > 0) {
            if (!execute_case(exe_path, tmp_input_path, tmp_output_path,
                              data + case_start, case_length,
                              &case_count, &last_printed)) {
                failed = 1;
            }
        }
    }

    if (case_count == 0 && !failed) {
        fprintf(stderr, "No test cases found in: %s\n", input_path);
    }
    if (last_printed != '\n' && last_printed != EOF) {
        putchar('\n');
    }
    fflush(stdout);

    remove(exe_path);
    remove(tmp_input_path);
    remove(tmp_output_path);
    free(data);
    return failed ? 1 : 0;
}
