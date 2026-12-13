#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <limits.h>

void print_ip_and_ls(void) {
    printf("\n=== IP addresses ===\n");
    system("ifconfig");

    printf("\n=== File list with sizes ===\n");
    system("ls -a -l");
}

void print_html_list(const char *path) {
    struct dirent **namelist;
    inn;

    n = scandir(path, &namelist, NULL, alphasort);
    if (n < 0) {
        perror("scandir");
        return;
    }

    printf("\n<html>\n");
    for (int i = 0; i < n; i++) {
        struct stat st;
        char full_path[PATH_MAX];
        snprintf(full_path, sizeof(full_path), "%s/%s", path, namelist[i]->d_name);

        if (stat(full_path, &st) == 0) {
            if (S_ISDIR(st.st_mode)) {
                printf("<a href=\"%s\"><b>%s</b></a><br>\n",
                       namelist[i]->d_name, namelist[i]->d_name);
            } else {
                printf("<a href=\"%s\"><i>%s</i></a><br>\n",
                       namelist[i]->d_name, namelist[i]->d_name);
            }
        }
        free(namelist[i]);
    }
    printf("</html>\n");

    free(namelist);
}

void list_current_directory(void) {
    char cwd[PATH_MAX];
    if (getcwd(cwd, sizeof(cwd)) == NULL) {
        perror("getcwd");
        return;
    }
    printf("\nCurrent directory: %s\n", cwd);
    print_html_list(cwd);
}

int main() {
    char input[256];
    char cwd[PATH_MAX];

    print_ip_and_ls();

    while (1) {
        list_current_directory();

        printf("\nNhap ten thu muc hoac '.' de len mot cap: ");
        if (fgets(input, sizeof(input), stdin) == NULL) {
            break;
        }

        input[strcspn(input, "\n")] = '\0';

        if (strcmp(input, "") == 0) {
            continue;
        }

        if (strcmp(input, ".") == 0) {
            if (getcwd(cwd, sizeof(cwd)) == NULL) {
                perror("getcwd");
                continue;
            }

            if (strcmp(cwd, "/") != 0) {
                if (chdir("..") != 0) {
                    perror("chdir ..");
                }
            } else {
                printf("Da o root.\n");
            }
            continue;
        }

        struct stat st;
        if (stat(input, &st) == 0 && S_ISDIR(st.st_mode)) {
            if (chdir(input) != 0) {
                perror("chdir");
            }
        } else {
            printf("Khong phai la thu muc hoac khong ton tai.\n");
        }
    }

    return 0;
}