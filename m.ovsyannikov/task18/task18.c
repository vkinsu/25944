
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <pwd.h>
#include <grp.h>
#include <time.h>
#include <string.h>

int main(int argc, char *argv[])
{
    if (argc > 1)
    {
        struct stat sb;
        struct group *grp;
        struct passwd *pwp;
        time_t mt;
        struct tm *mtime;

        for (int i = 1; i < argc; i++)
        {
            if (lstat(argv[i], &sb) == -1)
            {
                perror("Could not get information about the file");
                continue;
            }

            /* Тип файла */

            if (S_ISREG(sb.st_mode))
            {
                printf("-");
            }
            else if (S_ISDIR(sb.st_mode))
            {
                printf("d");
            }
            else
            {
                printf("?");
            }

            /* Права владельца */

            printf("%c", (sb.st_mode & S_IRUSR) ? 'r' : '-');
            printf("%c", (sb.st_mode & S_IWUSR) ? 'w' : '-');
            printf("%c", (sb.st_mode & S_IXUSR) ? 'x' : '-');

            /* Права группы */

            printf("%c", (sb.st_mode & S_IRGRP) ? 'r' : '-');
            printf("%c", (sb.st_mode & S_IWGRP) ? 'w' : '-');
            printf("%c", (sb.st_mode & S_IXGRP) ? 'x' : '-');

            /* Права остальных */

            printf("%c", (sb.st_mode & S_IROTH) ? 'r' : '-');
            printf("%c", (sb.st_mode & S_IWOTH) ? 'w' : '-');
            printf("%c", (sb.st_mode & S_IXOTH) ? 'x' : '-');

            /* Количество связей */

            printf(" %3llu", (unsigned long long)sb.st_nlink);

            /* Собственник и группа */

            pwp = getpwuid(sb.st_uid);
            grp = getgrgid(sb.st_gid);

            printf(" %-10s", pwp ? pwp->pw_name : "unknown");
            printf(" %-10s", grp ? grp->gr_name : "unknown");

            /* Размер файла */

            if (S_ISREG(sb.st_mode))
            {
                printf(" %7lld", (long long)sb.st_size);
            }
            else
            {
                printf(" %7s", "");
            }

            /* Дата модификации */

            mt = sb.st_mtime;
            mtime = localtime(&mt);

            if (mtime != NULL)
            {
                char month[12][4] = {
                    "Jan", "Feb", "Mar", "Apr",
                    "May", "Jun", "Jul", "Aug",
                    "Sep", "Oct", "Nov", "Dec"
                };

                printf(" %s %2d %02d:%02d",
                       month[mtime->tm_mon],
                       mtime->tm_mday,
                       mtime->tm_hour,
                       mtime->tm_min);
            }

            /* Имя файла без пути */

            char *name = strrchr(argv[i], '/');

            if (name != NULL)
            {
                name++;
            }
            else
            {
                name = argv[i];
            }

            printf(" %s\n", name);
        }
    }
    else
    {
        printf("Usage: ./task18 file1 file2 ...\n");
    }

    return 0;
}
