#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

// The trusted embedding host supplies all argv entries. Never expose this
// executable to a tenant. No guest-selected path, shell or environment.
int atto_native_launch(int argc, char **argv, const char *pkg, const char *symbol,
                       const char *digest, int64_t a, int64_t b) {
    if (argc != 9 || strcmp(argv[1], "regular") || strcmp(argv[2], pkg) ||
        strcmp(argv[3], symbol) || strcmp(argv[4], digest)) return 1;
    for (int i = 5; i <= 8; ++i)
        if (argv[i][0] != '/') return 1;
    char left[32], right[32];
    snprintf(left, sizeof left, "%" PRId64, a);
    snprintf(right, sizeof right, "%" PRId64, b);
    char *args[] = {argv[5],argv[6],"--profile","regular","--allow-native",argv[2],
                    argv[4],"--host",argv[7],argv[8],"call",argv[3],left,right,NULL};
    char *env[] = {NULL};
    execve(argv[5], args, env);
    return 126;
}
