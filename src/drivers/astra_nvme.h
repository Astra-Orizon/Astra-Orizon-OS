#ifndef ASTRA_NVME_H
#define ASTRA_NVME_H
void astra_disk_command(const char *arg, void (*print)(const char *));

typedef struct {
    char name[13];
    unsigned int size;
    unsigned int cluster;
    int directory;
} aevum_file_entry;

int aevum_files_list(
    const char *path,
    aevum_file_entry *entries,
    int capacity
);

int aevum_files_preview(
    unsigned int cluster,
    unsigned int size,
    char *buffer,
    unsigned int capacity
);

#endif

