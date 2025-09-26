#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"


int main(int argc, char* argv[]) {
  int c2f[2];//此处定义0为read 1为write
  int f2c[2];

  int result1 = pipe(c2f);//创建管道
  int result2 = pipe(f2c);

  int pid = fork();//分裂调用

  if (result1 < 0 || result2 < 0) {
    printf("Failed Creation!\n"); //管道创建失败，退出
    exit(-1);
  }

  if (pid < 0) {
    fprintf(2, "fork failed\n");
    close(c2f[0]);
    close(c2f[1]);
    close(f2c[0]);
    close(f2c[1]);
    exit(-1);//fork失败，退出
  }
  else if (pid == 0) {
    close(c2f[0]);//关闭子读父端口
    close(f2c[1]);//关闭父写子端口

    int parent_pid;//用于存储父pid
    char ping_buf[4];//用于存储ping

    //检测收pid
    if (read(f2c[0], &parent_pid, sizeof(int)) != sizeof(int)) {
      fprintf(2, "child read parent pid failed\n");
      exit(-1);
    }
    //开始子程序读父程序，然后写给父程序
    if (read(f2c[0], &ping_buf, sizeof(int)) != sizeof(int)) {
      fprintf(2, "child read from f2c failed\n");
      exit(-1);
    }
    else {
      fprintf(1, "%d: received ping from pid %d\n", getpid(), parent_pid);

      int child_pid = getpid();
      //发送子程序pid
      if (write(c2f[1], &child_pid, sizeof(int)) != sizeof(int)) {
        fprintf(2, "child write child PID failed\n");
        exit(-1);
      }

      //发送pong
      char pong_buf[] = "pong";
      if (write(c2f[1], pong_buf, 4) != 4) {
        fprintf(2, "child write pong failed\n");
        exit(-1);
      }

      close(f2c[0]);//关闭子端已使用的端口
      close(c2f[1]);
      exit(0);
    }
  }
  else {
    //父进程逻辑
    close(c2f[1]);
    close(f2c[0]); //同理 关闭无用窗口

    int parent_pid = getpid();
    char ping_buf[] = "ping";

    //同理 先后写pid与ping
    if (write(f2c[1], &parent_pid, sizeof(int)) != sizeof(int)) {
      fprintf(2, "parent write parent PID failed\n");
      exit(-1);
    }

    if (write(f2c[1], ping_buf, 4) != 4) {
      fprintf(2, "parent write ping failed\n");
      exit(-1);
    }

    int child_pid;
    char pong_baf[4];

    if (read(c2f[0], &child_pid, sizeof(int)) != sizeof(int)) {
      fprintf(2, "parent read child PID failed\n");
      exit(-1);
    }

    if (read(c2f[0], &pong_baf, 4) != 4) {
      fprintf(2, "parent read pong failed\n");
      exit(-1);
    }
    else {
      fprintf(1, "%d: received pong from pid %d\n", getpid(), child_pid);
    }

    close(f2c[1]);
    close(c2f[0]);//关闭已使用的父端口
    wait(0); //等待子程序结束的wait
    exit(0);
  }
}
