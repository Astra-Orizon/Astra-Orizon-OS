.section .rodata.aevum_bash,"a",@progbits
.balign 16
.global aev_desktop_bash_start
.global aev_desktop_bash_end
aev_desktop_bash_start:
.incbin "build/apps64/BASH.AEV"
aev_desktop_bash_end:
.section .note.GNU-stack,"",@progbits
