; ------------------------------------------------------------------
; What fat/k2_write.c needs from the card: one sector at a time, and the
; list of a folder. Part of k2file.asm, and written for k2lib. fat32.asm and
; sdcard.asm beside it are unmodified copies, and can only read the card.
; ------------------------------------------------------------------
        .section code

ERR_READ  = 6
ERR_WRITE = 10

; Ends whatever uses the card or the sector buffer: the open file, or music.
; Result: PARAM+0 = 0, or why there is no card. PARAM+2 = near address of the
; sector buffer, PARAM+4 = of struct K2Volume in k2_write.c.
card_begin
        stz mp3_live
        jsr file_close
        stz fat.status
        lda #<sd.sector
        sta PARAM+2
        lda #>sd.sector
        sta PARAM+3
        lda #<fat.part_lba
        sta PARAM+4
        lda #>fat.part_lba
        sta PARAM+5
        lda mounted
        beq +
        lda #0
        bra _done
+       lda error               ; why init failed
        bne _done
        lda #ERR_NOT_OPEN
_done   sta error
        sta PARAM+0
        rts
        .cerror fat.data_start != fat.part_lba + 4 || fat.root_clus != fat.part_lba + 12 || fat.cwd_clus != fat.part_lba + 16, "struct K2Volume differs"

; PARAM+0 sector (4), to the sector buffer. Result: PARAM+0 = 0, or the error
sector_read
        ldx #3
-       lda PARAM,x
        sta fat.lba,x
        dex
        bpl -
        jsr fat.read_sector
        lda #0
        bcs +
        lda #ERR_READ
+       sta PARAM+0
        rts

; PARAM+0 far destination (3), PARAM+3 room (3). Call card_begin first.
; Result: PARAM+0 = 0, or the error; PARAM+2 = number of 64-byte records (2)
folder_list
        ldx #2
-       lda PARAM,x
        sta fat.load_addr,x
        lda PARAM+3,x
        sta fat.load_max,x
        dex
        bpl -
        stz fat.load_max + 3
        jsr fat.dir_load
        lda fat.dir_count
        sta PARAM+2
        lda fat.dir_count + 1
        sta PARAM+3
        lda fat.status
        sta error
        sta PARAM+0
        rts

; PARAM+0 sector (4), from the sector buffer. Result: PARAM+0 = 0, or the error.
; CMD24, then CMD13: a card reports some failures only there.
sector_write
        lda PARAM+3             ; the card wants the highest byte first
        sta sd.arg + 0
        lda PARAM+2
        sta sd.arg + 1
        lda PARAM+1
        sta sd.arg + 2
        lda PARAM+0
        sta sd.arg + 3
        lda #$ff
        sta sd.crc              ; ignored in SPI mode, end bit must be 1
        lda #24
        jsr sd.command
        bcc _far
        cmp #0
        bne _far
        lda #$ff
        jsr sd.exchange
        bcc _far
        lda #$fe                ; start of the data
        jsr sd.exchange
        bcc _far
        bra _data
_far    jmp _fail
_data   #acc8idx16
        ldx #0
_byte   lda sd.sector,x
        sta @l sd.SPI_DATA
-       lda @l sd.SPI_CTRL
        bmi -
        inx
        cpx #512
        bne _byte
        #all8
        jsr idle                ; two CRC bytes, not checked by the card
        jsr idle
        ldy #0
_answer jsr idle
        bcc _fail
        cmp #$ff
        bne +
        dey
        bne _answer
        bra _fail
+       and #$1f
        sta write_answer
        lda #4                  ; a card may be busy for half a second
        sta write_tries
        ldx #0
        ldy #0
_busy   jsr idle                ; even a refused block can be followed by busy
        bcc _fail
        cmp #$ff
        beq _ready
        dey
        bne _busy
        dex
        bne _busy
        dec write_tries
        bne _busy
        bra _fail
_ready  lda write_answer
        cmp #5                  ; accepted
        bne _fail
        stz sd.arg + 0
        stz sd.arg + 1
        stz sd.arg + 2
        stz sd.arg + 3
        lda #13
        jsr sd.command
        bcc _fail
        cmp #0
        bne _fail
        jsr idle
        bcc _fail
        cmp #0
        bne _fail
        lda #0
        bra _done
_fail   #all8
        lda #ERR_WRITE
_done   pha
        jsr sd.deselect
        jsr idle                ; the card lets go of the line
        pla
        sta PARAM+0
        rts

idle    lda #$ff
        jmp sd.exchange

        .endsection

        .section variables
write_answer .byte 0
write_tries  .byte 0
        .endsection
