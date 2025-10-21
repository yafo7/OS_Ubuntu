// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"
#include "proc.h" // for cpuid()

void freerange(void *pa_start, void *pa_end);
void kfree_cpu(void *pa, int cpu); // 显式声明 kfree_cpu 函数

extern char end[]; // first address after kernel.
                   // defined by kernel.ld.

struct run {
  struct run *next;
};

struct {
  struct spinlock lock;
  struct run *freelist;
} kmem[NCPU]; // 每个 CPU 核心独立的 freelist 和锁

// 初始化每个 CPU 的 freelist
void
kinit()
{
  for (int i = 0; i < NCPU; i++) {
    initlock(&kmem[i].lock, "kmem");
  }
  freerange(end, (void*)PHYSTOP);
}

// 将空闲页分配到各 CPU 的 freelist
void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char*)PGROUNDUP((uint64)pa_start);
  for (; p + PGSIZE <= (char*)pa_end; p += PGSIZE) {
    int cpu = cpuid(); // 当前 CPU ID
    kfree_cpu(p, cpu); // 调用 kfree_cpu
  }
}

// 释放内存页到指定 CPU 的 freelist
void
kfree_cpu(void *pa, int cpu)
{
  struct run *r;

  if (((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)
    panic("kfree");

  memset(pa, 1, PGSIZE);

  r = (struct run*)pa;

  acquire(&kmem[cpu].lock);
  r->next = kmem[cpu].freelist;
  kmem[cpu].freelist = r;
  release(&kmem[cpu].lock);
}

// 释放内存页到当前 CPU 的 freelist
void
kfree(void *pa)
{
  int cpu = cpuid(); // 当前 CPU ID
  kfree_cpu(pa, cpu);
}

// 分配内存页
void *
kalloc(void)
{
  struct run *r;
  int cpu = cpuid(); // 当前 CPU ID

  acquire(&kmem[cpu].lock);
  r = kmem[cpu].freelist;
  if (r) {
    kmem[cpu].freelist = r->next;
    release(&kmem[cpu].lock);
    return (void*)r;
  }
  release(&kmem[cpu].lock);

  // 当前 CPU freelist 为空，尝试从其他 CPU 窃取内存
  for (int i = 0; i < NCPU; i++) {
    if (i == cpu) continue;
    acquire(&kmem[i].lock);
    r = kmem[i].freelist;
    if (r) {
      kmem[i].freelist = r->next;
      release(&kmem[i].lock);
      return (void*)r;
    }
    release(&kmem[i].lock);
  }

  return 0; // 所有 freelist 都为空
}
