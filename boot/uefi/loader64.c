/* Aevum OS native 64-bit UEFI loader: no libc, OS runtime, or third-party bootloader. */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef u64 usize;
typedef u64 efi_status;
typedef void *efi_handle;
#define EFIAPI __attribute__((ms_abi))
#define EFI_SUCCESS 0
#define ALLOCATE_ADDRESS 2
#define ALLOCATE_MAX_ADDRESS 1
#define EfiLoaderData 2

typedef struct {u32 data1;u16 data2,data3;u8 data4[8];} efi_guid;
typedef struct {u64 signature;u32 revision,header_size,crc32,reserved;} efi_table_header;
typedef struct {u32 type,pad;u64 physical_start,virtual_start,number_of_pages,attribute;} efi_memory_descriptor;

typedef efi_status (EFIAPI *efi_output_string)(void*,u16*);
typedef struct {void*reset;efi_output_string output_string;void*test_string;void*query_mode;void*set_mode;void*set_attribute;void*clear_screen;void*set_cursor_position;void*enable_cursor;void*mode;} simple_text_output;

typedef efi_status (EFIAPI *efi_allocate_pages)(u32,u32,usize,u64*);
typedef efi_status (EFIAPI *efi_get_memory_map)(usize*,void*,usize*,usize*,u32*);
typedef efi_status (EFIAPI *efi_free_pool)(void*);
typedef efi_status (EFIAPI *efi_exit_boot_services)(efi_handle,usize);
typedef efi_status (EFIAPI *efi_locate_protocol)(efi_guid*,void*,void**);
typedef struct {
    efi_table_header hdr;
    void*raise_tpl,*restore_tpl;
    efi_allocate_pages allocate_pages;
    void*free_pages;
    efi_get_memory_map get_memory_map;
    void*allocate_pool;
    efi_free_pool free_pool;
    void*create_event,*set_timer,*wait_for_event,*signal_event,*close_event,*check_event;
    void*install_protocol_interface,*reinstall_protocol_interface,*uninstall_protocol_interface,*handle_protocol,*reserved;
    void*register_protocol_notify,*locate_handle,*locate_device_path,*install_configuration_table;
    void*load_image,*start_image,*exit,*unload_image;
    efi_exit_boot_services exit_boot_services;
    void*get_next_monotonic_count,*stall,*set_watchdog_timer,*connect_controller,*disconnect_controller;
    void*open_protocol,*close_protocol,*open_protocol_information,*protocols_per_handle,*locate_handle_buffer;
    efi_locate_protocol locate_protocol;
} efi_boot_services;

typedef struct {
    efi_table_header hdr;u16*firmware_vendor;u32 firmware_revision;u32 pad;
    efi_handle console_in_handle;void*con_in;efi_handle console_out_handle;simple_text_output*con_out;
    efi_handle stderr_handle;simple_text_output*stderr;void*runtime_services;efi_boot_services*boot_services;
    usize table_entries;void*configuration_table;
} efi_system_table;

typedef struct {u32 red_mask,green_mask,blue_mask,reserved_mask;} gop_pixel_bitmask;
typedef struct {u32 version,horizontal_resolution,vertical_resolution,pixel_format;gop_pixel_bitmask pixel_information;u32 pixels_per_scanline;} gop_mode_info;
typedef struct {u32 max_mode,mode;gop_mode_info*info;usize info_size;u64 framebuffer_base;usize framebuffer_size;} gop_mode;
typedef efi_status (EFIAPI *gop_query_mode)(void*,u32,usize*,gop_mode_info**);
typedef efi_status (EFIAPI *gop_set_mode)(void*,u32);
typedef struct {gop_query_mode query_mode;gop_set_mode set_mode;void*blt;gop_mode*mode;} graphics_output_protocol;

typedef struct __attribute__((packed)) {
    u8 ident[16];u16 type,machine;u32 version,entry,phoff,shoff,flags;u16 ehsize,phentsize,phnum,shentsize,shnum,shstrndx;
} elf32_header;
typedef struct __attribute__((packed)) {u32 type,offset,vaddr,paddr,filesz,memsz,flags,align;} elf32_program_header;

typedef struct __attribute__((packed)) {
    u32 flags,mem_lower,mem_upper,boot_device,cmdline,mods_count,mods_addr,syms[4];
    u32 mmap_length,mmap_addr,drives_length,drives_addr,config_table,boot_loader_name,apm_table;
    u32 vbe_control_info,vbe_mode_info;u16 vbe_mode,vbe_interface_seg,vbe_interface_off,vbe_interface_len;
    u64 framebuffer_addr;u32 framebuffer_pitch,framebuffer_width,framebuffer_height;
    u8 framebuffer_bpp,framebuffer_type;
    u8 red_position,red_mask_size,green_position,green_mask_size,blue_position,blue_mask_size;
} multiboot_info;
typedef struct __attribute__((packed)) {u32 size,addr_low,addr_high,len_low,len_high,type;} multiboot_mmap_entry;

extern u8 _binary_kernel_elf_start[];
extern u8 _binary_kernel_elf_end[];
extern void EFIAPI enter_kernel64(u64 entry,u32 mbi);
static int kernel_load_error;

static void bytes_copy(void*d,const void*s,usize n){u8*dd=d;const u8*ss=s;while(n--)*dd++=*ss++;}
static void bytes_zero(void*d,usize n){u8*dd=d;while(n--)*dd++=0;}
static void print(simple_text_output*out,u16*s){if(out&&out->output_string)out->output_string(out,s);}
static int efi_error(efi_status s){return (s>>63)!=0;}
static u32 low_bit(u32 mask){u32 n=0;if(!mask)return 0;while(!(mask&1)){mask>>=1;n++;}return n;}
static u32 bit_count(u32 mask){u32 n=0;while(mask){n+=mask&1;mask>>=1;}return n;}

static int prepare_graphics(efi_boot_services*bs,graphics_output_protocol**out){
    efi_guid guid={0x9042a9de,0x23dc,0x4a38,{0x96,0xfb,0x7a,0xde,0xd0,0x80,0x51,0x6a}};
    graphics_output_protocol*gop=0;if(efi_error(bs->locate_protocol(&guid,0,(void**)&gop))||!gop||!gop->mode)return 0;
    u32 selected=gop->mode->mode,best=0;
    for(u32 i=0;i<gop->mode->max_mode;i++){
        usize sz=0;gop_mode_info*info=0;
        if(!efi_error(gop->query_mode(gop,i,&sz,&info))&&info){
            u32 score=0;
            if(info->pixel_format!=3){
                if(info->horizontal_resolution==1360&&info->vertical_resolution==768)score=4;
                else if(info->horizontal_resolution==1280&&info->vertical_resolution==720)score=3;
                else if(info->horizontal_resolution==1024&&info->vertical_resolution==768)score=2;
                else if(info->horizontal_resolution==640&&info->vertical_resolution==480)score=1;}
            if(score>best){best=score;selected=i;}
            bs->free_pool(info);}}
    if(selected!=gop->mode->mode&&!efi_error(gop->set_mode(gop,selected))){}
    if(!gop->mode->info||gop->mode->info->pixel_format==3)return 0;
    *out=gop;return 1;}

/* Carry the active display's EDID through ExitBootServices as a Multiboot
 * module. Firmware owns the original protocol buffer. */
static void pass_active_edid(efi_boot_services *bs, graphics_output_protocol *gop,
                             multiboot_info *mb, u8 *area){
    efi_guid active={0xbd8c1056,0x9f36,0x44ec,{0x92,0xa8,0xa6,0x33,0x7f,0x81,0x79,0x86}};
    efi_guid graphics={0x9042a9de,0x23dc,0x4a38,{0x96,0xfb,0x7a,0xde,0xd0,0x80,0x51,0x6a}};
    typedef struct {u32 size; u8 *data;} edid_protocol;
    typedef efi_status (EFIAPI *locate_fn)(u32,efi_guid*,void*,usize*,efi_handle**);
    typedef efi_status (EFIAPI *handle_fn)(efi_handle,efi_guid*,void**);
    locate_fn locate=(locate_fn)bs->locate_handle_buffer;
    handle_fn get=(handle_fn)bs->handle_protocol;
    usize count=0;
    efi_handle *handles=0;
    if(efi_error(locate(2,&active,0,&count,&handles)))return;
    for(usize i=0;i<count;i++){
        void *display=0;
        edid_protocol *edid=0;
        if(count!=1 && (efi_error(get(handles[i],&graphics,&display)) || display!=gop))continue;
        if(efi_error(get(handles[i],&active,(void**)&edid)) || !edid || !edid->data ||
           edid->size<128 || edid->size>2048)continue;
        u32 *module=(u32*)area;
        u8 *name=area+16,*data=area+64;
        bytes_copy(name,"aevum-active-edid",18);
        bytes_copy(data,edid->data,edid->size);
        module[0]=(u32)(usize)data;
        module[1]=module[0]+edid->size;
        module[2]=(u32)(usize)name;
        mb->mods_addr=(u32)(usize)module;
        mb->mods_count=1;
        mb->flags|=1u<<3;
        break;
    }
    bs->free_pool(handles);
}


typedef struct __attribute__((packed)) {
    u8 ident[16];
    u16 type, machine;
    u32 version;
    u64 entry, phoff, shoff;
    u32 flags;
    u16 ehsize, phentsize, phnum;
    u16 shentsize, shnum, shstrndx;
} elf64_header;

typedef struct __attribute__((packed)) {
    u32 type, flags;
    u64 offset, vaddr, paddr;
    u64 filesz, memsz, align;
} elf64_program_header;

static int load_embedded_kernel(
    efi_boot_services *bs, u64 *entry_out)
{
    u64 size = (u64)(_binary_kernel_elf_end -
                     _binary_kernel_elf_start);

    if(size < sizeof(elf64_header)){
        kernel_load_error=1;
        return 0;
    }

    elf64_header *eh =
        (elf64_header*)_binary_kernel_elf_start;

    if(eh->ident[0]!=0x7f ||
       eh->ident[1]!='E' ||
       eh->ident[2]!='L' ||
       eh->ident[3]!='F' ||
       eh->ident[4]!=2 ||
       eh->ident[5]!=1 ||
       eh->machine!=62 ||
       eh->type!=2 ||
       eh->phentsize!=sizeof(elf64_program_header) ||
       eh->phoff>size ||
       eh->phnum>(size-eh->phoff)/eh->phentsize){
        kernel_load_error=1;
        return 0;
    }

    elf64_program_header *ph =
        (void*)(_binary_kernel_elf_start+eh->phoff);

    u64 lo=~0ULL, hi=0;
    int entry_valid=0;

    for(u32 i=0;i<eh->phnum;i++){
        if(ph[i].type!=1 || !ph[i].memsz)continue;

        if(ph[i].filesz>ph[i].memsz ||
           ph[i].offset>size ||
           ph[i].filesz>size-ph[i].offset ||
           ph[i].paddr>=0x100000000ULL ||
           ph[i].memsz>0x100000000ULL-ph[i].paddr ||
           ph[i].vaddr!=ph[i].paddr){
            kernel_load_error=2;
            return 0;
        }

        u64 a=ph[i].paddr&~4095ULL;
        u64 b=(ph[i].paddr+ph[i].memsz+4095)&~4095ULL;

        if(a<lo)lo=a;
        if(b>hi)hi=b;

        if((ph[i].flags&1) &&
           eh->entry>=ph[i].paddr &&
           eh->entry-ph[i].paddr<ph[i].memsz)
            entry_valid=1;
    }

    if(hi<=lo || !entry_valid){
        kernel_load_error=2;
        return 0;
    }

    u64 target=lo;

    if(efi_error(bs->allocate_pages(
        ALLOCATE_ADDRESS,EfiLoaderData,
        (hi-lo)/4096,&target))){
        kernel_load_error=3;
        return 0;
    }

    bytes_zero((void*)lo,hi-lo);

    for(u32 i=0;i<eh->phnum;i++){
        if(ph[i].type!=1 || !ph[i].memsz)continue;

        bytes_copy((void*)ph[i].paddr,
            _binary_kernel_elf_start+ph[i].offset,
            ph[i].filesz);
    }

    *entry_out=eh->entry;
    return 1;
}

static int usable_memory_type(u32 t){return t==7;}

/* GNU-EFI's _start shim converts the firmware ABI to the normal C ABI before
 * calling efi_main.  Firmware protocol callbacks above still use EFIAPI. */

static void boot_error_wait64(efi_boot_services *bs){
    if(bs && bs->stall){
        typedef efi_status (EFIAPI *stall_fn)(usize);
        ((stall_fn)bs->stall)(15000000);
    }
}

efi_status efi_main(efi_handle image,efi_system_table*st){
    simple_text_output*out=st?st->con_out:0;efi_boot_services*bs=st?st->boot_services:0;
    print(out,L"Aevum OS native 64-bit UEFI loader\r\n");if(!bs){return 1;}
    if(((u64)(usize)&efi_main)>>32){print(out,L"Astra: UEFI loader was placed above 4 GiB\r\n");boot_error_wait64(bs);return 8;}
    graphics_output_protocol*gop=0;if(!prepare_graphics(bs,&gop)){print(out,L"Astra: GOP framebuffer unavailable\r\n");boot_error_wait64(bs);return 2;}
    if(gop->mode->framebuffer_base>>32){print(out,L"Astra: framebuffer is above 4 GiB\r\n");boot_error_wait64(bs);return 3;}
    u64 kernel_entry=0;if(!load_embedded_kernel(bs,&kernel_entry)){
        if(kernel_load_error==1)print(out,L"Astra: embedded kernel ELF is invalid\r\n");
        else if(kernel_load_error==2)print(out,L"Astra: embedded kernel segments are invalid\r\n");
        else if(kernel_load_error==3)print(out,L"Astra: kernel physical range is unavailable\r\n");
        else print(out,L"Astra: embedded kernel load failed\r\n");
        boot_error_wait64(bs);return 4;}

    u64 work=0xffffffffull;if(efi_error(bs->allocate_pages(ALLOCATE_MAX_ADDRESS,EfiLoaderData,32,&work))){print(out,L"Astra: boot-data allocation failed\r\n");boot_error_wait64(bs);return 5;}
    bytes_zero((void*)(usize)work,32*4096);multiboot_info*mb=(multiboot_info*)(usize)work;
    void*raw_map=(void*)(usize)(work+4096);usize raw_capacity=60*1024;
    multiboot_mmap_entry*out_map=(multiboot_mmap_entry*)(usize)(work+64*1024);
    gop_mode_info*gi=gop->mode->info;mb->flags=(1u<<0)|(1u<<6)|(1u<<12);mb->mem_lower=640;
    mb->framebuffer_addr=gop->mode->framebuffer_base;mb->framebuffer_pitch=gi->pixels_per_scanline*4;
    mb->framebuffer_width=gi->horizontal_resolution;mb->framebuffer_height=gi->vertical_resolution;mb->framebuffer_bpp=32;mb->framebuffer_type=1;
    if(gi->pixel_format==0){mb->red_position=0;mb->green_position=8;mb->blue_position=16;mb->red_mask_size=mb->green_mask_size=mb->blue_mask_size=8;}
    else if(gi->pixel_format==1){mb->red_position=16;mb->green_position=8;mb->blue_position=0;mb->red_mask_size=mb->green_mask_size=mb->blue_mask_size=8;}
    else{mb->red_position=(u8)low_bit(gi->pixel_information.red_mask);mb->green_position=(u8)low_bit(gi->pixel_information.green_mask);mb->blue_position=(u8)low_bit(gi->pixel_information.blue_mask);mb->red_mask_size=(u8)bit_count(gi->pixel_information.red_mask);mb->green_mask_size=(u8)bit_count(gi->pixel_information.green_mask);mb->blue_mask_size=(u8)bit_count(gi->pixel_information.blue_mask);}

    pass_active_edid(bs,gop,mb,(u8*)(usize)(work+256));

    for(int attempt=0;attempt<4;attempt++){
        usize map_size=raw_capacity,map_key=0,desc_size=0;u32 desc_version=0;
        efi_status s=bs->get_memory_map(&map_size,raw_map,&map_key,&desc_size,&desc_version);
        if(efi_error(s)||!desc_size||map_size>raw_capacity){print(out,L"Astra: UEFI memory map failed\r\n");boot_error_wait64(bs);return 6;}
        u32 count=0;u64 usable_kb=0;
        for(usize off=0;off+desc_size<=map_size&&count<2048;off+=desc_size){
            efi_memory_descriptor*d=(efi_memory_descriptor*)((u8*)raw_map+off);multiboot_mmap_entry*m=&out_map[count++];
            m->size=20;m->addr_low=(u32)d->physical_start;m->addr_high=(u32)(d->physical_start>>32);u64 len=d->number_of_pages*4096;
            m->len_low=(u32)len;m->len_high=(u32)(len>>32);m->type=usable_memory_type(d->type)?1:2;if(m->type==1)usable_kb+=len/1024;}
        mb->mmap_addr=(u32)(usize)out_map;mb->mmap_length=count*sizeof(multiboot_mmap_entry);mb->mem_upper=usable_kb>640?(u32)(usable_kb-640):0;
        s=bs->exit_boot_services(image,map_key);
        if(!efi_error(s)){enter_kernel64(kernel_entry,(u32)(usize)mb);for(;;);}
    }
    print(out,L"Astra: ExitBootServices failed\r\n");boot_error_wait64(bs);return 7;
}
