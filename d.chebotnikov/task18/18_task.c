#include <sys/types.h>
#include <sys/stat.h>
#include <grp.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static void mode_string(mode_t mode, char result[11])
{
    result[0] = S_ISDIR(mode) ? 'd' : S_ISREG(mode) ? '-' : '?';
    result[1] = mode & S_IRUSR ? 'r' : '-';
    result[2] = mode & S_IWUSR ? 'w' : '-';
    result[3] = mode & S_IXUSR ? 'x' : '-';
    result[4] = mode & S_IRGRP ? 'r' : '-';
    result[5] = mode & S_IWGRP ? 'w' : '-';
    result[6] = mode & S_IXGRP ? 'x' : '-';
    result[7] = mode & S_IROTH ? 'r' : '-';
    result[8] = mode & S_IWOTH ? 'w' : '-';
    result[9] = mode & S_IXOTH ? 'x' : '-';
    result[10] = '\0';
}

static void file_name(const char *path, char *result, size_t result_size)
{
    const char *start, *end;
    size_t length;

    end = path + strlen(path);
    while (end > path + 1 && end[-1] == '/')
        --end;

    start = end;
    while (start > path && start[-1] != '/')
        --start;

    length = (size_t)(end - start);
    if (length >= result_size)
        length = result_size - 1;
    memcpy(result, start, length);
    result[length] = '\0';
}

static int print_file(const char *path)
{
    struct stat information;
    struct passwd *owner;
    struct group *group;
    struct tm *modification_time;
    char mode[11], owner_name[32], group_name[32];
    char size[32], date[32], name[1024];

    if (lstat(path, &information) == -1) {
        perror(path);
        return -1;
    }

    mode_string(information.st_mode, mode);

    owner = getpwuid(information.st_uid);
    if (owner != NULL)
        snprintf(owner_name, sizeof owner_name, "%s", owner->pw_name);
    else
        snprintf(owner_name, sizeof owner_name, "%lu",
            (unsigned long)information.st_uid);

    group = getgrgid(information.st_gid);
    if (group != NULL)
        snprintf(group_name, sizeof group_name, "%s", group->gr_name);
    else
        snprintf(group_name, sizeof group_name, "%lu",
            (unsigned long)information.st_gid);

    if (S_ISREG(information.st_mode))
        snprintf(size, sizeof size, "%lld", (long long)information.st_size);
    else
        size[0] = '\0';

    modification_time = localtime(&information.st_mtime);
    if (modification_time == NULL ||
        strftime(date, sizeof date, "%Y-%m-%d %H:%M", modification_time) == 0)
        snprintf(date, sizeof date, "?");

    file_name(path, name, sizeof name);

    printf("%-10s %4lu %-12s %-12s %10s %-16s %s\n",
        mode, (unsigned long)information.st_nlink, owner_name, group_name,
        size, date, name);
    return 0;
}

int main(int argc, char **argv)
{
    int i, failed = 0;

    if (argc < 2) {
        fprintf(stderr, "Usage: %s file ...\n", argv[0]);
        return EXIT_FAILURE;
    }

    printf("%-10s %4s %-12s %-12s %10s %-16s %s\n",
        "MODE", "LINK", "OWNER", "GROUP", "SIZE", "MODIFIED", "NAME");

    for (i = 1; i < argc; ++i) {
        if (print_file(argv[i]) == -1)
            failed = 1;
    }

    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
