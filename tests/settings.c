/* Host fault injection. Compile with gcc -std=c11 tests/settings.c -o settings-test.
 * Substitute RAM for the two physical erase pages and a deterministic checksum
 * for the radio MAC. Exercise the actual storage, validation and selection code. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define FLASH_PAGE_SIZE 2048
_Alignas(8) uint8_t __settings_start__[4096];
#define FLASH_BASE ((uintptr_t)__settings_start__)
#define FLASH_TYPEERASE_PAGES 1
#define FLASH_TYPEPROGRAM_DOUBLEWORD 2
#define HAL_OK 0
#define __DSB() ((void)0)
#define __HAL_FLASH_CLEAR_FLAG(x) ((void)0)
#define FLASH_ECCR_ECCD 1
static struct {unsigned ECCR;} regs;
#define FLASH (&regs)
typedef struct {unsigned TypeErase,Page,NbPages;} FLASH_EraseInitTypeDef;
typedef struct {uint8_t value[16];} Config;
static Config cfg;
static unsigned self,testing;
static int saveFailed,limit=5,erases,locked=1;
static int valid(Config c){return c.value[0]<10;}
static uint64_t tag(const uint8_t *p,unsigned n){
  uint64_t h=1;
  while(n--)h=h*131+*p++;
  return h;
}
static int HAL_FLASH_Unlock(void){locked=0;return 0;}
static void HAL_FLASH_Lock(void){locked=1;}
static int HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *e,uint32_t *error){
  assert(!locked && e->Page<2 && e->NbPages==1);
  *error=0;
  erases++;
  memset(__settings_start__+2048*e->Page,255,2048);
  return 0;
}
static int HAL_FLASH_Program(unsigned kind,uintptr_t addr,uint64_t word){
  assert(!locked && kind==2 && addr%8==0 && addr>=FLASH_BASE && addr+8<=FLASH_BASE+4096);
  if(!limit)return 1;
  limit--;
  memcpy((void *)addr,&word,8);
  return 0;
}
#include "../firmware/LoRaButton/SubGHz_Phy/App/settings_store.h"

static void boot(void){
  activePage=-1;
  memset(&latest,0,sizeof latest);
  memset(&cfg,0,sizeof cfg);
  testing=0;
  loadSettings();
}
int main(void){
  memset(__settings_start__,255,4096);
  boot();
  assert(activePage==-1 && !testing);
  cfg.value[0]=3;
  testing=1;
  confirmSettings();
  assert(!saveFailed && locked);
  boot();
  assert(activePage==0 && cfg.value[0]==3 && testing);
  confirmSettings();
  assert(erases==1);
  for(int i=0;i<5;i++){
    limit=i;
    cfg.value[0]=7;
    testing=0;
    confirmSettings();
    assert(saveFailed && locked);
    boot();
    assert(activePage==0 && cfg.value[0]==3 && testing);
  }
  limit=5;
  cfg.value[0]=8; /* temporary trial must never leak into a probe-state save */
  testing=0;
  saveSettings();
  boot();
  assert(activePage==1 && cfg.value[0]==3 && !testing);
  __settings_start__[2048+16]^=1;
  boot();
  assert(activePage==0 && testing);
  self=1;
  boot();
  assert(activePage==-1 && !testing);
  self=0;
  boot();
  limit=5;
  cfg.value[0]=6;
  confirmSettings();
  limit=5;
  cfg.value[0]=7;
  confirmSettings();
  boot();
  assert(activePage==0 && cfg.value[0]==7);
  puts("Settings recovery checks passed");
}
