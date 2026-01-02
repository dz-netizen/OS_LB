#include <stdio.h>
#include <unistd.h>

/**
 * The ascii airplane is designed by Joan Stark
 * from: https://www.asciiart.eu/vehicles/airplanes
 */

// static char blank[] = {"                                                                   "};
// static char plane1[] = {"         _       "};
// static char plane2[] = {"       -=\\`\\     "};
// static char plane3[] = {"   |\\ ____\\_\\__  "};
// static char plane4[] = {" -=\\c`\"\"\"\"\"\"\" \"`)"};
// static char plane5[] = {"    `~~~~~/ /~~` "};
// static char plane6[] = {"      -==/ /     "};
// static char plane7[] = {"        '-'      "};

int main(void)
{
    int j = 10;

    while (1)
    {
        for (int i = 0; i < 50; i++)
        {
            /* move */
            sys_move_cursor(i, j + 0);
            // printf("%s", plane1);
            printf("         _       ");
            sys_move_cursor(i, j + 1);
            // printf("%s", plane2);
            printf("       -=\\`\\     ");

            sys_move_cursor(i, j + 2);
            // printf("%s", plane3);
            printf("   |\\ ____\\_\\__  ");

            sys_move_cursor(i, j + 3);
            // printf("%s", plane4);
            printf(" -=\\c`\"\"\"\"\"\"\" \"`)");
            sys_move_cursor(i, j + 4);
            // printf("%s", plane5);
            printf("    `~~~~~/ /~~` ");

            sys_move_cursor(i, j + 5);
            // printf("%s", plane6);
            printf("      -==/ /     ");
            sys_move_cursor(i, j + 6);
            // printf("%s", plane7);
            printf("        '-'      ");
        }

        sys_move_cursor(0, j + 0);
        // printf("%s", blank);
        printf("                                                                   ");
        sys_move_cursor(0, j + 1);
        printf("                                                                   ");

        sys_move_cursor(0, j + 2);
        printf("                                                                   ");

        sys_move_cursor(0, j + 3);
        printf("                                                                   ");

        sys_move_cursor(0, j + 4);
        printf("                                                                   ");

        sys_move_cursor(0, j + 5);
        printf("                                                                   ");

        sys_move_cursor(0, j + 6);
        printf("                                                                   ");
    }

    return 0;
}
