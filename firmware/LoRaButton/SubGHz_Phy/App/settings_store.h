/* Included once by subghz_phy_app.c after Config, valid() and tag().
 * Two independent erase pages. Only the inactive page is ever erased.
 * The final aligned doubleword authenticates the entire versioned record
 * with the pair key, so a torn write or a different pair is rejected. */
#include <stddef.h>

#define SETTINGS_FORMAT 0x31424c53u
typedef struct {
  uint32_t format, sequence, board, probing;
  Config radio;
  uint64_t seal;
} SavedSettings;
_Static_assert(offsetof(SavedSettings,seal)==32 && sizeof(SavedSettings)==40,"settings layout");
_Static_assert(FLASH_PAGE_SIZE==2048,"check linker reservation");

extern uint8_t __settings_start__[];
static int activePage=-1;
static SavedSettings latest;
static Config confirmedRadio;
static volatile int readingSettings,readFault;

/* A power interruption can leave an uncorrectable flash doubleword.
 * Only recover an ECC NMI while explicitly reading the settings pages. */
int Settings_HandleEcc(void){
  if(!readingSettings || !(FLASH->ECCR & FLASH_ECCR_ECCD))return 0;
  readFault=1;
  __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ECCD);
  __DSB();
  return 1;
}

static uintptr_t pageAddress(unsigned page){
  return (uintptr_t)__settings_start__ + page*FLASH_PAGE_SIZE;
}

static int readSettings(unsigned page,SavedSettings *r){
  const volatile uint32_t *src=(const volatile uint32_t *)(uintptr_t)pageAddress(page);
  uint32_t words[sizeof(*r)/4];
  readFault=0;
  readingSettings=1;
  for(unsigned i=0;i<sizeof(words)/4 && !readFault;i++)words[i]=src[i];
  __DSB();
  readingSettings=0;
  if(readFault)return 0;
  memcpy(r,words,sizeof(*r));
  return r->format==SETTINGS_FORMAT && r->board==self && r->probing<=1 &&
    valid(r->radio) && r->seal!=UINT64_MAX &&
    r->seal==tag((const uint8_t *)r,offsetof(SavedSettings,seal));
}

static void loadSettings(void){
  for(int i=0;i<2;i++){
    SavedSettings r;
    if(readSettings(i,&r) && (activePage<0 || (int32_t)(r.sequence-latest.sequence)>0)){
      activePage=i;
      latest=r;
    }
  }
  if(activePage>=0){
    cfg=latest.radio;
    testing=latest.probing;
  }
  confirmedRadio=cfg;
}

static int writeSettings(void){
  if(activePage>=0 && latest.probing==testing &&
     !memcmp(&latest.radio,&confirmedRadio,sizeof(Config)))return 1;
  unsigned page=activePage==0 ? 1 : 0;
  uintptr_t address=pageAddress(page);
  uint32_t error;
  SavedSettings next={SETTINGS_FORMAT,latest.sequence+1,self,testing,confirmedRadio,0},check;
  next.seal=tag((const uint8_t *)&next,offsetof(SavedSettings,seal));
  if(next.seal==UINT64_MAX || HAL_FLASH_Unlock()!=HAL_OK)return 0;
  __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_SR_ERRORS | FLASH_FLAG_EOP);
  FLASH_EraseInitTypeDef erase={.TypeErase=FLASH_TYPEERASE_PAGES,
    .Page=(address-FLASH_BASE)/FLASH_PAGE_SIZE,.NbPages=1};
  int ok=HAL_FLASHEx_Erase(&erase,&error)==HAL_OK;
  for(unsigned i=0;ok && i<sizeof(next);i+=8){
    uint64_t word;
    memcpy(&word,(const uint8_t *)&next+i,8);
    ok=HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD,address+i,word)==HAL_OK;
  }
  HAL_FLASH_Lock();
  if(!ok || !readSettings(page,&check) || memcmp(&check,&next,sizeof(next)))return 0;
  activePage=page;
  latest=next;
  return 1;
}

static void saveSettings(void){
  saveFailed=!writeSettings();
}

static void confirmSettings(void){
  confirmedRadio=cfg;
  saveSettings();
}
