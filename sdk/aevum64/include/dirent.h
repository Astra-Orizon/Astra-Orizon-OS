#ifndef AEV_DIRENT_H
#define AEV_DIRENT_H
#include <sys/types.h>
#define DT_UNKNOWN 0
#define DT_DIR 4
#define DT_REG 8
struct dirent {ino_t d_ino;unsigned char d_type;char d_name[256];};
typedef struct aev_dir DIR;
DIR *opendir(const char *);
struct dirent *readdir(DIR *);
int closedir(DIR *);
void rewinddir(DIR *);
#endif
