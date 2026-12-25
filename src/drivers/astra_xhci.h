#ifndef ASTRA_XHCI_H
#define ASTRA_XHCI_H

#define ASTRA_USB_REPORT_KEYBOARD 1
#define ASTRA_USB_REPORT_MOUSE    2
#define ASTRA_USB_REPORT_GAMEPAD  3
#define ASTRA_USB_REPORT_K60      4

typedef struct astra_usb_report {
    unsigned char type;
    unsigned char length;
    unsigned char data[64];
} astra_usb_report_t;

/* mmio is the physical base of an xHCI BAR below 4 GiB. */
int astra_xhci_init(unsigned int mmio);
int astra_xhci_poll(astra_usb_report_t *report);
int astra_xhci_keyboard_ready(void);
int astra_xhci_mouse_ready(void);
int astra_xhci_gamepad_ready(void);
int astra_xhci_debug_code(void);

#endif
