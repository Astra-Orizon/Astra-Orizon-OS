#ifndef ASTRA_R8168_H
#define ASTRA_R8168_H

int astra_r8168_init(unsigned int mmio,unsigned char mac[6]);
void astra_r8168_send(const unsigned char *frame,unsigned int length);
unsigned short astra_r8168_recv(unsigned char *frame,unsigned short maximum);
int astra_r8168_link_up(void);
unsigned int astra_r8168_tx_packets(void);
unsigned int astra_r8168_rx_packets(void);
int astra_r8168_debug_code(void);

#endif
