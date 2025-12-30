/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *            Copyright (C) 2018 Institute of Computing Technology, CAS
 *               Author : Han Shukai (email : hanshukai@ict.ac.cn)
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *                  The shell acts as a task running in user mode.
 *       The main function is to make system calls through the user's output.
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this
 * software and associated documentation files (the "Software"), to deal in the Software
 * without restriction, including without limitation the rights to use, copy, modify,
 * merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
 * persons to whom the Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * */

#include <stdio.h>
#include <stdint.h>
#include <unistd.h>
#include <string.h>
#include <ctype.h>

#define SHELL_BEGIN 20
#define BUFFER_MAX_SIZE 100
#define ARG_MAX_NUM 20
#define ARG_MAX_LEN 20

char buffer[BUFFER_MAX_SIZE];
char argv[ARG_MAX_NUM][ARG_MAX_LEN];

int parse_arguments(char* buffer);

int atoi(const char *s)
{
    int num = 0;
    int sign = 1;

    if (*s == '-') {
        sign = -1;
        s++;
    }

    while (*s >= '0' && *s <= '9') {
        num = num * 10 + (*s - '0');
        s++;
    }
    return num * sign;
}

int main(void)
{
    sys_move_cursor(0, SHELL_BEGIN);
    printf("------------------- COMMAND -------------------\n");
    printf("> root@UCAS_OS: ");
    int pos = 0;
    int  input_finish;
    char ch;

    while (1)
    {
        // TODO [P3-task1]: call syscall to read UART port
        input_finish = 0;
        while((ch = sys_getchar())==255);
        // TODO [P3-task1]: parse input
        // note: backspace maybe 8('\b') or 127(delete)
        if((ch=='\b'|| ch == 127)&&pos > 0){
            sys_write_ch(ch);
            sys_reflush();
            buffer[--pos] = '\0';
        }
        else if(ch=='\n'||ch == '\r'){
            sys_write_ch(ch);
            sys_reflush();
            buffer[pos] = '\0';
            input_finish = 1;
        }
        else {
            sys_write_ch(ch);
            sys_reflush();
            buffer[pos++] = ch;
        } 
        
        if(input_finish==0){
            continue;
        }
        int argc;
        pos = 0;
        argc = parse_arguments(buffer);
        // TODO [P3-task1]: ps, exec, kill, clear  
        // process show
        if(strcmp("ps",argv[0]) == 0 && argc == 1){
            sys_ps();
        }
        // execute 
        else if(strcmp("exec",argv[0]) == 0){
            int background = (strcmp("&",argv[argc-1])== 0 )? 1:0;

            int exec_argc = argc - background - 1;
            char* exec_argv[ARG_MAX_NUM];
            for(int i = 1;i < argc - background;i++){
                exec_argv[i-1] = argv[i];
            }

            pid_t pid = sys_exec(argv[1],exec_argc,exec_argv);

            if(pid!=0){
                printf("\n Info: execute %s successfully,pid = %d \n ",argv[1],pid);
                if(!background) sys_waitpid(pid);
            }
            else {
                printf("\nError: execute failed!!! \n ");
            }
        }
        // kill
        else if(strcmp("kill",argv[0])==0){
            pid_t pid = atoi(argv[1]);
            if(sys_kill(pid)==1){
                printf("Info: kill successfully,pid = %d \n ",pid);
            }
            else {
                printf("Error: can't find the process of pid %d \n ",pid);
            }
        }
        // clear
        else if(strcmp("clear",argv[0])==0){
            sys_clear();
            sys_move_cursor(0,SHELL_BEGIN);
            printf("========================== COMMAND =========================\n ");
        }
        else{
            printf("\n Error: Unkown command %s \n ",argv[0]);
        }

        printf("> root@UCAS_OS:");
        /************************************************************/
        /* Do not touch this comment. Reserved for future projects. */
        /************************************************************/    
        
        // TODO [P3-task1]: parse input
        // note: backspace maybe 8('\b') or 127(delete)

        // TODO [P3-task1]: ps, exec, kill, clear   

        /************************************************************/
<<<<<<< HEAD
        /* Do not touch this comment. Reserved for future projects. */
        /************************************************************/     
=======
        // TODO [P6-task1]: mkfs, statfs, cd, mkdir, rmdir, ls

        // TODO [P6-task2]: touch, cat, ln, ls -l, rm
        /************************************************************/
>>>>>>> add1259f1add5fa22da3cf3f7fe7cc55ca3c7a9c
    }

    return 0;
}
int parse_arguments(char* buffer){
    int i;
    int argc=0;
    for(i=0;i<ARG_MAX_NUM;i++){
        argv[i][0] = '\0';
    }
    while(1){
        while(isspace(*buffer)) buffer++;

        if(*buffer == '\0') break;

        if(argc > ARG_MAX_NUM) break;

        int j = 0;
        while(*buffer!='\0' && j < ARG_MAX_LEN -1  && !isspace(*buffer)){
            argv[argc][j++] = *buffer;
            buffer++;
        }
        argv[argc][j] = '\0';
        argc ++;
    }
    return argc;
}
