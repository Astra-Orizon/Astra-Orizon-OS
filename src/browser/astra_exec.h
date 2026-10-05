#ifndef ASTRA_EXEC_H
#define ASTRA_EXEC_H

/* Astra-native executable container. It is intentionally unrelated to ELF,
 * POSIX, Linux, or any host executable format. */
#define ASTRA_EXEC_MAGIC 0x41584531u /* AXE1 */
#define ASTRA_EXEC_VERSION 1u
typedef struct {
    unsigned int magic, version, entry_offset, code_size, data_size;
    unsigned int flags, required_memory, checksum;
} astra_exec_header_t;

#define ASTRA_EXEC_FLAG_USER 1u
#define ASTRA_EXEC_FLAG_GUI  2u

int astra_exec_validate(const unsigned char *image, unsigned int length,
                        astra_exec_header_t *header);

#endif
