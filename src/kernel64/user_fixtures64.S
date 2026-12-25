.section .rodata
.global aev_HELLO_start
.global aev_HELLO_end
aev_HELLO_start:
.incbin "build/apps64/HELLO.AEV"
aev_HELLO_end:
.global aev_UD_start
.global aev_UD_end
aev_UD_start:
.incbin "build/apps64/UD.AEV"
aev_UD_end:
.global aev_KREAD_start
.global aev_KREAD_end
aev_KREAD_start:
.incbin "build/apps64/KREAD.AEV"
aev_KREAD_end:
.global aev_CODEWRITE_start
.global aev_CODEWRITE_end
aev_CODEWRITE_start:
.incbin "build/apps64/CODEWRITE.AEV"
aev_CODEWRITE_end:
.global aev_STACKNX_start
.global aev_STACKNX_end
aev_STACKNX_start:
.incbin "build/apps64/STACKNX.AEV"
aev_STACKNX_end:
.global aev_BADPTR_start
.global aev_BADPTR_end
aev_BADPTR_start:
.incbin "build/apps64/BADPTR.AEV"
aev_BADPTR_end:
.global aev_PORTIO_start
.global aev_PORTIO_end
aev_PORTIO_start:
.incbin "build/apps64/PORTIO.AEV"
aev_PORTIO_end:
.global aev_DATA_start
.global aev_DATA_end
aev_DATA_start:
.incbin "build/apps64/DATA.AEV"
aev_DATA_end:
.global aev_PIPE_start
.global aev_PIPE_end
aev_PIPE_start:
.incbin "build/apps64/PIPE.AEV"
aev_PIPE_end:
.global aev_FOREIGN_start
.global aev_FOREIGN_end
aev_FOREIGN_start:
.incbin "build/apps64/FOREIGN.AEV"
aev_FOREIGN_end:
.global aev_RUNTIME_start
.global aev_RUNTIME_end
aev_RUNTIME_start:
.incbin "build/apps64/RUNTIME.AEV"
aev_RUNTIME_end:
.global aev_EXEC_start
.global aev_EXEC_end
aev_EXEC_start:
.incbin "build/apps64/EXEC.AEV"
aev_EXEC_end:
.global aev_SIGNAL_start
.global aev_SIGNAL_end
aev_SIGNAL_start:
.incbin "build/apps64/SIGNAL.AEV"
aev_SIGNAL_end:
.global aev_IO_start
.global aev_IO_end
aev_IO_start:
.incbin "build/apps64/IO.AEV"
aev_IO_end:
.global aev_STAGE4_start
.global aev_STAGE4_end
aev_STAGE4_start:
.incbin "build/apps64/STAGE4.AEV"
aev_STAGE4_end:
.section .note.GNU-stack,"",@progbits
