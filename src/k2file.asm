; ------------------------------------------------------------------
; k2file -- SD card files, and MP3/WAV streaming, for k2lib.
;
; init_sd() copies this module to $C000, which is free RAM in flat mode, and
; calls it through the jump table below. Variables are part of the image, so
; every init_sd() starts from a clean state.
;
; The second part, for the VS1053b, goes to $0200 and is copied there by
; init_mp3(). build.sh writes the two parts to k2file.bin and k2mp3.bin.
;
; Same calling contract as k2drv.asm. Direct page $E8-$FC is private.
; The jump table order is an ABI shared with fat/k2_file.c, fat/k2_write.c and
; audio/k2_mp3.c. Append only.
;
; src/audio/vs1053b.asm is an unmodified copy from Core2Test, and
; src/fat/ sdcard.asm, fat32.asm and chip.asm from Core2Test-mmu. build.sh assembles
; them with sd.SD_WAIT = 1 (poll BUSY for every byte). Their default, 0, is
; only for the 25 MHz core, which has not been released (2026-12-23).
; ------------------------------------------------------------------
        .cpu "65816"
        .autsiz
        .include "fat/chip.asm"

MMU_WINDOW = 0
PARAM    = $e0
NAME_MAX = 52                   ; longest name fat32.asm can match

ERR_NOT_FOUND = 5               ; same number as fat.status
ERR_NOT_OPEN  = 8
ERR_CARD      = $10             ; + sd.stage

        .virtual $e8
        .dsection dpage
        .cerror * > $fd, "direct page overrun"
        .endvirtual

        * = $c000
        .dsection file
        .cerror * > $e000, "module overruns $C000-$DFFF"

        * = $0200
        .dsection mp3
        .cerror * > $1000, "MP3 module leaves too little stack"

        .section file
        jmp file_init           ; $c000
        jmp file_open           ; $c003
        jmp file_read           ; $c006
        jmp file_close          ; $c009
        jmp file_info           ; $c00c
        jmp card_begin          ; $c00f, for fat/k2_write.c from here on
        jmp sector_read         ; $c012
        jmp sector_write        ; $c015
        jmp folder_list         ; $c018

; Result: PARAM+0 = 0, or the error
file_init
        jsr sd.init
        lda sd.result
        cmp #1
        beq _mount
        lda sd.stage
        ora #ERR_CARD
        bra _done
_mount  jsr fat.mount
        lda fat.status          ; 1-3 on failure
        bne _done
        lda #1
        sta mounted
        lda #0
_done   sta error
        sta PARAM+0
        rts

; PARAM+0 near address (2) of the name. Result: PARAM+0 = 0, or the error
file_open
        stz mp3_live            ; they share the sector buffer
        jsr file_close
        lda mounted
        bne +
        lda error               ; why init failed
        bne _done
        lda #ERR_NOT_OPEN
        bra _done
+       ldy #0
-       lda (PARAM),y
        beq +
        iny
        cpy #NAME_MAX + 1
        bne -
        bra _none
+       cpy #0
        beq _none
        lda PARAM+0
        sta fat.fname
        lda PARAM+1
        sta fat.fname + 1
        stz fat.status          ; an earlier failure must not block this one
        jsr fat.stream_open
        bcc _fail
        stz buf_left
        stz buf_left + 1
        lda #1
        sta is_open
        lda #0
        bra _done
_none   lda #ERR_NOT_FOUND
        bra _done
_fail   lda fat.status
_done   sta error
        sta PARAM+0
        rts

; PARAM+0 far destination (3), PARAM+3 length (3).
; Result: PARAM+3 bytes read (3); fewer than asked means end of file or error.
file_read
        #all16
        lda PARAM+3
        sta want
        lda PARAM+5
        and #$00ff
        sta want + 2
        stz PARAM+3
        #all8
        stz PARAM+5
        lda is_open
        bne _next
        lda error
        bne +
        lda #ERR_NOT_OPEN
        sta error
+       rts

_next   #all16
        lda want
        ora want + 2
        bne +
        jmp _done
+
        lda buf_left
        bne _have
        #all8
        jsr fat.stream_next
        bcs +
        jmp _end
+
        #all16
        lda fat.chunk
        sta buf_left
        stz buf_pos

_have   lda want + 2            ; n = min(want, buf_left)
        bne _all
        lda want
        cmp buf_left
        bcc _set
_all    lda buf_left
_set    sta n

        ldx buf_pos
        ldy #0
        lsr a
        beq _odd                ; n = 1
        sta words
_word   lda sd.sector,x
        sta [PARAM],y
        inx
        inx
        iny
        iny
        dec words
        bne _word
_odd    lda n
        lsr a
        bcc _copied
        sep #$20
        .as
        lda sd.sector,x
        sta [PARAM],y
        rep #$20
        .al

_copied lda buf_pos
        clc
        adc n
        sta buf_pos
        lda buf_left
        sec
        sbc n
        sta buf_left
        lda want
        sec
        sbc n
        sta want
        bcs +
        dec want + 2
+       lda PARAM+3
        clc
        adc n
        sta PARAM+3
        bcc +
        sep #$20
        .as
        inc PARAM+5
        rep #$20
        .al
+       lda PARAM+0
        clc
        adc n
        sta PARAM+0
        bcc +
        sep #$20
        .as
        inc PARAM+2
        rep #$20
        .al
+       jmp _next

        .as
_end    #all8
        lda fat.status          ; 0 at a clean end of file
        beq _done
        sta error
        stz is_open
_done   #all8
        rts

file_close
        jsr fat.stream_stop
        stz is_open
        rts

; Result: PARAM+0 size (4) of the last file opened, PARAM+4 last error
file_info
        #all16
        lda fat.loaded
        sta PARAM+0
        lda fat.loaded + 2
        sta PARAM+2
        #all8
        lda error
        sta PARAM+4
        rts

; The drivers' diagnostic printers are never called.
terminal .namespace
write
newline
        rts
        .endnamespace

        .dsection code

mounted  .byte 0
is_open  .byte 0
mp3_live .byte 0                ; the open file belongs to the MP3 part
error    .byte 0
want     .dword 0
n        .word 0
words    .word 0
buf_pos  .word 0
buf_left .word 0
        .dsection variables

        .include "fat/sdcard.asm"
        .include "fat/fat32.asm"
        .include "fat/write.asm"
        .endsection

; ------------------------------------------------------------------
        .section mp3
        jmp mp3_init            ; $0200
        jmp mp3_start           ; $0203
        jmp mp3_update          ; $0206
        jmp mp3_stop            ; $0209

; Every entry returns ARG+0 = 1 while playing, and ARG+1 = vs1053.status
mp3_init
        jsr vs1053.init
        bra mp3_result

; Play the file opened by file_open.
mp3_start
        lda is_open
        beq mp3_result
        stz is_open             ; file_read must not take its data
        jsr get_sof
        jsr vs1053.stream_start
        lda #1
        sta mp3_live
        bra mp3_result

mp3_update
        lda mp3_live
        beq mp3_result
        jsr get_sof
        jsr vs1053.play_streamed
mp3_result
        stz PARAM+0
        lda vs1053.status
        sta PARAM+1
        lda mp3_live
        beq _done
        lda vs1053.stream_state
        cmp #vs1053.STREAM_PLAYING
        beq _yes
        cmp #vs1053.STREAM_TAIL
        beq _yes
        stz mp3_live
_done   rts
_yes    lda #1
        sta PARAM+0
        rts

mp3_stop
        stz mp3_live
        jsr file_close
        lda vs1053.stream_state
        beq mp3_result          ; nothing played since the last stop
        jsr vs1053.stop
        bra mp3_result

; The 60 Hz counter lives in the main driver. A copy per call is enough: the
; VS1053b code never waits for it to change on the streaming path.
get_sof jsr $202a               ; k2drv get_frames
        lda PARAM+0
        sta irq.sof_counter
        rts

irq     .namespace
sof_counter .byte 0
        .endnamespace

MP3_FILE_BITRATE_KBPS = 128     ; only if the header cannot be recognised

        .dsection code
        .dsection variables

        .include "audio/vs1053b.asm"
        .endsection

        .cerror sd.SD_WAIT == 0, "assemble with -D sd.SD_WAIT=1 (released core)"
