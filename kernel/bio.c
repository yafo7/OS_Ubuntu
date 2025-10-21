// Buffer cache.
//
// The buffer cache is a linked list of buf structures holding
// cached copies of disk block contents.  Caching disk blocks
// in memory reduces the number of disk reads and also provides
// a synchronization point for disk blocks used by multiple processes.
//
// Interface:
// * To get a buffer for a particular disk block, call bread.
// * After changing buffer data, call bwrite to write it to disk.
// * When done with the buffer, call brelse.
// * Do not use the buffer after calling brelse.
// * Only one process at a time can use a buffer,
//     so do not keep them longer than necessary.


#include "types.h"
#include "param.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "riscv.h"
#include "defs.h"
#include "fs.h"
#include "buf.h"

#define NBUCKET 13

// 哈希函数：根据块号计算哈希值
static uint
hash(uint blockno) {
  return blockno % NBUCKET;
}

struct {
  struct spinlock lock[NBUCKET];  // 每个哈希桶的锁
  struct buf buf[NBUF];           // 缓存块数组
  
  // 哈希桶：每个桶有自己的链表头
  struct buf bucket[NBUCKET];
} bcache;

void
binit(void)
{
  struct buf *b;
  int i;

  // 初始化所有哈希桶的锁
  for(i = 0; i < NBUCKET; i++){
    initlock(&bcache.lock[i], "bcache");
    // 初始化每个桶为空链表
    bcache.bucket[i].next = &bcache.bucket[i];
    bcache.bucket[i].prev = &bcache.bucket[i];
  }

  // 初始化所有缓存块，初始分配到桶0
  for(b = bcache.buf; b < bcache.buf+NBUF; b++){
    initsleeplock(&b->lock, "buffer");
    // 将缓存块添加到桶0
    b->next = bcache.bucket[0].next;
    b->prev = &bcache.bucket[0];
    bcache.bucket[0].next->prev = b;
    bcache.bucket[0].next = b;
  }
}

// 在磁盘缓存中查找设备dev的块blockno
// 如果未找到，分配一个缓存块
// 无论哪种情况，返回已锁定的缓存块
static struct buf*
bget(uint dev, uint blockno)
{
  struct buf *b;
  uint key = hash(blockno);

  acquire(&bcache.lock[key]);

  // 检查块是否已在此桶中缓存？
  for(b = bcache.bucket[key].next; b != &bcache.bucket[key]; b = b->next){
    if(b->dev == dev && b->blockno == blockno){
      b->refcnt++;
      release(&bcache.lock[key]);
      acquiresleep(&b->lock);
      return b;
    }
  }

  // 未在此桶中缓存
  // 首先在此桶中查找未使用的缓存块
  for(b = bcache.bucket[key].next; b != &bcache.bucket[key]; b = b->next){
    if(b->refcnt == 0) {
      // 在此桶中找到未使用的缓存块
      b->dev = dev;
      b->blockno = blockno;
      b->valid = 0;
      b->refcnt = 1;
      release(&bcache.lock[key]);
      acquiresleep(&b->lock);
      return b;
    }
  }

  // 此桶中没有未使用的缓存块，在其他桶中查找
  // 需要搜索其他桶，要小心死锁
  // 释放当前桶锁，逐个尝试其他桶
  release(&bcache.lock[key]);

  // 按顺序尝试其他桶
  for(int i = 0; i < NBUCKET; i++){
    if(i == key) continue; // 跳过原始桶

    acquire(&bcache.lock[i]);
    
    // 在此桶中查找未使用的缓存块
    for(b = bcache.bucket[i].next; b != &bcache.bucket[i]; b = b->next){
      if(b->refcnt == 0) {
        // 找到未使用的缓存块，将其移动到正确的桶
        // 从当前桶中移除
        b->next->prev = b->prev;
        b->prev->next = b->next;
        
        // 添加到正确的桶
        acquire(&bcache.lock[key]);
        b->next = bcache.bucket[key].next;
        b->prev = &bcache.bucket[key];
        bcache.bucket[key].next->prev = b;
        bcache.bucket[key].next = b;
        
        b->dev = dev;
        b->blockno = blockno;
        b->valid = 0;
        b->refcnt = 1;
        
        release(&bcache.lock[key]);
        release(&bcache.lock[i]);
        acquiresleep(&b->lock);
        return b;
      }
    }
    release(&bcache.lock[i]);
  }

  // 如果执行到这里，说明在任何桶中都没有找到缓存块
  panic("bget: no buffers");
}

// 返回包含指定块内容的已锁定缓存块
struct buf*
bread(uint dev, uint blockno)
{
  struct buf *b;

  b = bget(dev, blockno);
  if(!b->valid) {
    virtio_disk_rw(b, 0);
    b->valid = 1;
  }
  return b;
}

// 将缓存块b的内容写入磁盘，必须已锁定
void
bwrite(struct buf *b)
{
  if(!holdingsleep(&b->lock))
    panic("bwrite");
  virtio_disk_rw(b, 1);
}

// 释放已锁定的缓存块
// 移动到其桶中最常使用列表的头部
void
brelse(struct buf *b)
{
  if(!holdingsleep(&b->lock))
    panic("brelse");

  releasesleep(&b->lock);

  uint key = hash(b->blockno);
  acquire(&bcache.lock[key]);
  b->refcnt--;
  if (b->refcnt == 0) {
    // 没有人在等待它
    // 移动到桶的头部（最近使用）
    b->next->prev = b->prev;
    b->prev->next = b->next;
    b->next = bcache.bucket[key].next;
    b->prev = &bcache.bucket[key];
    bcache.bucket[key].next->prev = b;
    bcache.bucket[key].next = b;
  }
  
  release(&bcache.lock[key]);
}

void
bpin(struct buf *b) {
  uint key = hash(b->blockno);
  acquire(&bcache.lock[key]);
  b->refcnt++;
  release(&bcache.lock[key]);
}

void
bunpin(struct buf *b) {
  uint key = hash(b->blockno);
  acquire(&bcache.lock[key]);
  b->refcnt--;
  release(&bcache.lock[key]);
}
