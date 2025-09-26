#include "kernel/types.h"
#include "kernel/fs.h"
#include "kernel/stat.h"
#include "user/user.h"

void find(char* path, const char* filename)
{
  char buf[512], * p;//存储path的数组空间
  int fd;//打开路径文件描述参数
  struct dirent de;//目录项结构体
  struct stat st;//查找文件格式结构体：文件/目录

  //检测目标路径打开
  if ((fd = open(path, 0)) < 0) {
    fprintf(2, "find: cannot open %s\n", path);
    return;
  }

  //获取路径状态
  if (fstat(fd, &st) < 0) {
    fprintf(2, "find: cannot fstat %s\n", path);
    close(fd);
    return;
  }

  //函数使用格式，若第一个参数不是目录则报错
  if (st.type != T_DIR) {
    fprintf(2, "usage: find <DIRECTORY> <filename>\n");
    return;
  }

  // 检查路径长度，避免溢出
  if (strlen(path) + 1 + DIRSIZ + 1 > sizeof buf) {
    fprintf(2, "find: path too long\n");
    return;
  }
  strcpy(buf, path);
  p = buf + strlen(buf);
  *p++ = '/'; 

  // 遍历目录下的所有子项
  while (read(fd, &de, sizeof de) == sizeof de) {
    if (de.inum == 0)// 跳过“空目录项”
      continue;

    memmove(p, de.name, DIRSIZ);
    // 手动加字符串结束符
    for (int i = 0; i < DIRSIZ; i++) {
      if (p[i] == '\0') break;
    }

    if (stat(buf, &st) < 0) {
      fprintf(2, "find: cannot stat %s\n", buf);
      continue;
    }

    //第一参数为目录，且跳过当前目录（.）和父目录（..），防止无限递归和程序崩溃
    if (st.type == T_DIR) {
      if (strcmp(p, ".") != 0 && strcmp(p, "..") != 0) {
        find(buf, filename);
      }
    }
    if (strcmp(filename, p) == 0) {
      printf("%s\n", buf);
    }
  }

  close(fd);
}

int main(int argc, char* argv[])
{
  if (argc != 3) {
    fprintf(2, "usage: find <directory> <filename>\n");
    exit(1);
  }
  find(argv[1], argv[2]);
  exit(0);
}

