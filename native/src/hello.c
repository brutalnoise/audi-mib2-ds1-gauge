/* Native QNX test built with clang + lld, no QNX SDK. */
typedef struct _FILE FILE;
FILE *fopen(const char *, const char *);
int fprintf(FILE *, const char *, ...);
int fclose(FILE *);
int printf(const char *, ...);
int getpid(void);
int main(int argc, char **argv, char **envp) {
    const char *path = argc > 1 ? argv[1] : "/tmp/hello_native.txt";
    FILE *f = fopen(path, "w");
    if (!f) return 2;
    fprintf(f, "hello from a native program built without the QNX SDK\n");
    fprintf(f, "argc=%d pid=%d\n", argc, getpid());
    for (int i = 0; envp && envp[i] && i < 5; i++) fprintf(f, "env[%d]=%s\n", i, envp[i]);
    fclose(f);
    printf("hello ok\n");
    return 0;
}
