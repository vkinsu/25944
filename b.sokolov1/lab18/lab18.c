#include <stdio.h>
#include <inttypes.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <pwd.h>
#include <grp.h>
#include <time.h>
#include <string.h>

static void mode_string(mode_t mode, char permissions[11])
{
    const mode_t masks[] = {
        S_IRUSR, S_IWUSR, S_IXUSR,
        S_IRGRP, S_IWGRP, S_IXGRP,
        S_IROTH, S_IWOTH, S_IXOTH
    };

    permissions[0] = S_ISDIR(mode) ? 'd' : S_ISREG(mode) ? '-' : '?';
    for (int index = 0; index < 9; ++index)
        permissions[index + 1] = (mode & masks[index]) ? "rwx"[index % 3] : '-';
    permissions[10] = '\0';
}

static void print_name(const char *path)
{
    size_t end = strlen(path);
    while (end > 1 && path[end - 1] == '/')
        --end;

    size_t start = end;
    while (start > 0 && path[start - 1] != '/')
        --start;

    if (start == end && end > 0)
        --start;
    printf("%.*s\n", (int)(end - start), path + start);
}

static int print_file(const char *path)
{
    struct stat info;
    if (lstat(path, &info) == -1) {
        perror(path);
        return 1;
    }

    char date[32];
    struct tm *modified = localtime(&info.st_mtime);
    if (modified == NULL) {
        fprintf(stderr, "%s: cannot convert mod time\n", path);
        return 1;
    }
    if (strftime(date, sizeof date, "%Y-%m-%d %H:%M", modified) == 0) {
        fprintf(stderr, "%s: cannot format mod time\n", path);
        return 1;
    }

    char permissions[11];
    mode_string(info.st_mode, permissions);
    printf("%s %3" PRIuMAX " ", permissions, (uintmax_t)info.st_nlink);

    struct passwd *owner = getpwuid(info.st_uid);
    if (owner != NULL)
        printf("%-12s ", owner->pw_name);
    else
        printf("%-12" PRIuMAX " ", (uintmax_t)info.st_uid);

    struct group *group = getgrgid(info.st_gid);
    if (group != NULL)
        printf("%-12s ", group->gr_name);
    else
        printf("%-12" PRIuMAX " ", (uintmax_t)info.st_gid);

    if (S_ISREG(info.st_mode))
        printf("%10" PRIdMAX " ", (intmax_t)info.st_size);
    else
        printf("%10s ", "");

    printf("%s ", date);
    print_name(path);
    return 0;
}

int main(int argc, char *argv[])
{
    if (argc < 2) {
        fprintf(stderr, "Usage: %s file...\n", argv[0]);
        return 1;
    }

    int result = 0;
    for (int index = 1; index < argc; ++index)
        if (print_file(argv[index]) != 0)
            result = 1;

    return result;
}
