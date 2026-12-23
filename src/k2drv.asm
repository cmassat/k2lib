; ------------------------------------------------------------------
; k2drv -- 65816 driver for C programs built with oscar64 (F256K2, Core2x).
;
; Assembled on its own, embedded at $2000, called through the jump table
; below. The compiler never sees 65816 code.
;
; Contract for every entry:
;   - called with jsr, native mode, A/X/Y 8-bit, D = 0, DBR = 0
;     (only `boot` and `init_native` may be entered in emulation mode)
;   - returns the same way; A/X/Y are clobbered
;   - arguments and results go through ARG ($E0-$E7)
;
; The jump table order is an ABI shared with k2.c. Append only.
; ------------------------------------------------------------------
        .cpu "65816"
        .autsiz

ARG     = $e0
C_START = $4000                 ; oscar64 startup region, see include/k2.h

MMU_MEM_CTRL     = $0000
MMU_IO_CTRL      = $0001
MMU_EDIT_SLOT_HI = $0003
MMU_EDIT_SLOT7   = $000f
SLOT7_SHADOW     = $010000      ; 8 KB, scratch during init_flat only

INT_PENDING0 = $f01660
INT_MASK0    = $f0166c
SOF_BIT      = $01
SOL_BIT      = $02
LINT_CTRL    = $f01018           ; write only: these three read as the beam
LINT_ROW     = $f01019           ; two for each bitmap line
RAST_ROW     = $f0101a           ; the beam: the picture starts at RAST_TOP
RAST_TOP     = 45

MSTR_CTRL_0 = $f01000
MSTR_CTRL_1 = $f01001
BRDR_CTRL   = $f01004
MT_CTRL     = $f01300
MT_CURSOR   = $f01301
MT_TEXT     = $f01304
MT_COLOR    = $f01308
FG_LUT0     = $f08000
BG_LUT0     = $f08800
FONT_ADDR   = $f0a000

COLS       = 80
ROWS       = 60
ROW_BYTES  = COLS * 2
SCR_BYTES  = ROW_BYTES * ROWS
OPL_LOW    = $f01580             ; register number, lower half
OPL_DATA   = $f01581
OPL_HIGH   = $f01582             ; register number, upper half

TEXT_ADDR  = $100000            ; both planes in one bank: mvn needs that
COLOR_ADDR = $105000

all8    .macro
        sep #$30
        .as
        .xs
        .endm
all16   .macro
        rep #$30
        .al
        .xl
        .endm

        * = $2000
        jmp boot                ; $2000  PGZ entry
        jmp init_native         ; $2003
        jmp init_flat           ; $2006
        jmp init_text           ; $2009
        jmp far_read            ; $200c
        jmp far_write           ; $200f
        jmp far_fill            ; $2012
        jmp far_peek            ; $2015
        jmp far_poke            ; $2018
        jmp put_char            ; $201b
        jmp put_string          ; $201e
        jmp goto_xy             ; $2021
        jmp set_color           ; $2024
        jmp clear               ; $2027
        jmp get_frames          ; $202a
        jmp wait_frame          ; $202d
        jmp halt                ; $2030
        jmp vgm_run             ; $2033
        jmp far_move            ; $2036
        jmp set_lines           ; $2039

; ------------------------------------------------------------------
; Known state whatever launched us, then the C startup in emulation mode.
; ------------------------------------------------------------------
boot
        sei
        cld
        clc
        xce
        #all16
        lda #0
        tcd
        phk
        plb
        sec
        xce                     ; emulation: forces 8-bit and S = $01xx
        .as
        .xs
        ldx #$ff
        txs
        jsr C_START
halt
        bra halt                ; not wai: interrupts may never be on

; ------------------------------------------------------------------
; Emulation -> native, 8-bit registers, and move the stack from page 1 to
; page $1F so it can grow to several KB. Only return addresses are on it, so
; the live part can simply be copied. Harmless if already native.
; ------------------------------------------------------------------
init_native
        clc
        xce
        bcc _done               ; carry = old E: was already native
        #all16
        tsc                     ; $01xx
        ora #$1f00              ; $1fxx
        tay
        ldx #$fe
_copy   lda $0100,x
        sta $1f00,x
        dex
        dex
        bpl _copy
        tyx
        txs
_done   #all8
        rts

; ------------------------------------------------------------------
; Flat SRAM, flat I/O, RAM-backed vectors, start-of-frame interrupt on.
; Order is load-bearing; it is Core2Test's irq.init_mem / irq.install.
; ------------------------------------------------------------------
init_flat
        jsr init_native
        lda flat_on
        beq _go
        rts
_go     sei
        lda MMU_MEM_CTRL
        ora #$08                ; SRAM_EN
        sta MMU_MEM_CTRL

        rep #$10
        .xl
        ldx #0
_out    lda $e000,x
        sta SLOT7_SHADOW,x
        inx
        cpx #$2000
        bne _out

        lda MMU_MEM_CTRL
        ora #$80                ; EDIT_EN
        sta MMU_MEM_CTRL
        lda MMU_EDIT_SLOT_HI
        and #$3f
        sta MMU_EDIT_SLOT_HI
        lda #$07                ; slot 7 -> SRAM $00E000
        sta MMU_EDIT_SLOT7

        ldx #0
_back   lda SLOT7_SHADOW,x
        sta $e000,x
        inx
        cpx #$2000
        bne _back

        lda MMU_MEM_CTRL
        and #$7f
        sta MMU_MEM_CTRL

        lda MMU_IO_CTRL
        ora #$30                ; MOVE_IO + MOVE_FLASH
        sta MMU_IO_CTRL

        ldx #3                  ; mask and acknowledge everything
        lda #$ff
_mask   sta INT_MASK0,x
        sta INT_PENDING0,x
        dex
        bpl _mask

        #all16
        lda #stray
        sta $ffe4               ; COP
        sta $ffe6               ; BRK
        sta $ffe8               ; ABORT
        sta $ffea               ; NMI
        lda #irq
        sta $ffee               ; IRQ
        #all8

        lda #0
        sta LINT_CTRL
        lda #$ff ^ SOF_BIT ^ SOL_BIT
        sta INT_MASK0
        lda #1
        sta flat_on
        cli
        rts

; ------------------------------------------------------------------
; Start of frame, and the line interrupt with its list of writes. rti restores
; the interrupted widths; the pushes are 16-bit so that B survives too.
; ------------------------------------------------------------------
irq
        #all16
        pha
        phx
        phy
        phb
        phd
        lda #0
        tcd
        #all8
        phk
        plb
        lda MMU_IO_CTRL         ; the list may switch the sprite half
        pha
        lda INT_PENDING0
        and #SOF_BIT | SOL_BIT
        sta INT_PENDING0        ; write 1 to clear
        lsr a
        bcc _line
        inc frames
        bne +
        inc frames + 1
+       #all16
        ldx line_next           ; a new list starts with a frame
        stx line_at
        beq _off
        lda @w 0,x
        beq _write
        bpl _arm                ; always still to come
        bra _off
_line   beq _out
        #all16
        ldx line_at
        beq _off
        lda @w 0,x
        bpl _write              ; its line has come: no need to ask the beam
        bra _off

; X = next entry. Do it now if the beam is there, or is about to be.
_check  lda @w 0,x
        bmi _off
        beq _write              ; row 0 is at once, in the vertical blank
_beam   lda RAST_ROW
        cmp RAST_ROW            ; it may change between the two bytes
        bne _beam
        sec
        sbc #RAST_TOP - 1       ; the row after this one
        sec
        sbc @w 0,x
        bpl _write
        lda @w 0,x
_arm    sta LINT_ROW
        sep #$20
        lda #1
        bra _ctrl
_off    sep #$20
        lda #0
_ctrl   sta LINT_CTRL
_out    #all8
        pla
        sta MMU_IO_CTRL
        #all16
        pld
        plb
        ply
        plx
        pla
        rti

; Entry: row (2; negative ends the list), register in bank $F0 (2), data in
; bank 0 (2), length (1), sprite half (1; 0 or $40).
; Last byte first: a sprite then gets its new Y before anything else. The other
; way, VICKY may draw a line of it with the new size in the old place (seen on a K2).
_write  txa
        clc
        adc #8
        sta line_at
        sep #$20
        .as
        lda MMU_IO_CTRL
        and #$bf
        ora @w 7,x
        sta MMU_IO_CTRL
        rep #$20
        .al
        lda @w 6,x
        and #$00ff
        dec a
        pha
        clc
        adc @w 2,x
        tay
        lda 1,s
        clc
        adc @w 4,x
        tax
        pla
        mvp #0, #`INT_PENDING0
        phk
        plb                     ; mvp left DBR at the I/O bank
        ldx line_at
        bra _check
stray   rti

; ARG+0 list for the next frame on (2), or 0 for none
set_lines
        rep #$20
        .al
        lda ARG+0
        sta line_next
        sep #$20
        .as
        rts

; ------------------------------------------------------------------
; ARG+0 far address (3), ARG+3 near address (2), ARG+5 length (2)
; ------------------------------------------------------------------
far_read
        #all16
        ldy ARG+5
        tya
        lsr a
        bcc _even
        dey                     ; odd length: top byte on its own
        sep #$20
        lda [ARG],y
        sta (ARG+3),y
        rep #$20
_even   cpy #0
        beq _done
_loop   dey
        dey
        lda [ARG],y
        sta (ARG+3),y
        cpy #0
        bne _loop
_done   #all8
        rts

far_write
        #all16
        ldy ARG+5
        tya
        lsr a
        bcc _even
        dey
        sep #$20
        lda (ARG+3),y
        sta [ARG],y
        rep #$20
_even   cpy #0
        beq _done
_loop   dey
        dey
        lda (ARG+3),y
        sta [ARG],y
        cpy #0
        bne _loop
_done   #all8
        rts

; ARG+0 far address (3), ARG+3 value, ARG+5 length (2)
far_fill
        rep #$10
        .xl
        lda ARG+3
        sta ARG+4               ; two copies, to store 16 bits at a time
        ldy ARG+5
        beq _done
        lda ARG+5
        lsr a
        bcc _even
        dey                     ; odd length: top byte on its own
        lda ARG+3
        sta [ARG],y
        cpy #0
        beq _done
_even   rep #$20
        .al
        lda ARG+3
_loop   dey
        dey
        sta [ARG],y             ; leaves the flags from dey
        bne _loop
_done   #all8
        rts

; ARG+0 destination (3), ARG+3 source (3), ARG+6 length - 1 (2).
; Neither side may cross a bank: mvn wraps there. far_copy in k2.c splits.
far_move
        lda ARG+2
        sta _move + 1           ; mvn is opcode, destination bank, source bank
        lda ARG+5
        sta _move + 2
        #all16
        ldy ARG+0
        ldx ARG+3
        lda ARG+6
_move   mvn #0, #0
        phk
        plb                     ; mvn left DBR at the destination bank
        #all8
        rts

; Exactly one 8-bit access, so these are safe on I/O registers.
far_peek
        lda [ARG]
        sta ARG+3
        rts
far_poke
        lda ARG+3
        sta [ARG]
        rts

; ------------------------------------------------------------------
; 80 x 60 memory text, 8x8 font. Register writes follow textpic, which is
; proven on hardware.
; ------------------------------------------------------------------
init_text
        jsr init_flat
        lda #0
        sta MT_CTRL
        sta MT_CURSOR
        sta BRDR_CTRL

        rep #$10
        .xl
        ldx #0
_font   lda @l font,x
        sta FONT_ADDR,x
        inx
        cpx #$0800
        bne _font

        ldx #0
_pal    lda @l palette,x
        sta FG_LUT0,x
        sta BG_LUT0,x
        inx
        cpx #palette_end - palette
        bne _pal
        lda #0
_black  sta FG_LUT0,x
        sta BG_LUT0,x
        inx
        cpx #$0400
        bne _black
        #all8

        jsr clear

        lda #<TEXT_ADDR
        sta MT_TEXT
        lda #>TEXT_ADDR
        sta MT_TEXT + 1
        lda #`TEXT_ADDR
        sta MT_TEXT + 2
        lda #<COLOR_ADDR
        sta MT_COLOR
        lda #>COLOR_ADDR
        sta MT_COLOR + 1
        lda #`COLOR_ADDR
        sta MT_COLOR + 2

        lda MSTR_CTRL_1
        and #$fe                ; 60 Hz, 480 lines
        ora #$c0                ; memory text, show its background
        sta MSTR_CTRL_1
        lda #$01                ; text only
        sta MSTR_CTRL_0
        sta MT_CTRL             ; memory text on, 8x8
        rts

; Colour cell: low byte background, high byte foreground.
; ARG+0 foreground, ARG+1 background
set_color
        lda ARG+0
        sta color + 1
        lda ARG+1
        sta color
        rts

; ARG+0 x, ARG+1 y. Out-of-range values are clamped.
goto_xy
        lda ARG+0
        cmp #COLS
        bcc +
        lda #COLS - 1
+       sta pos_x
        lda ARG+1
        cmp #ROWS
        bcc +
        lda #ROWS - 1
+       sta pos_y
        rts

clear
        stz pos_x
        stz pos_y
        #all16
        ldx #SCR_BYTES - 2
_loop   lda #$0020
        sta TEXT_ADDR,x
        lda color
        sta COLOR_ADDR,x
        dex
        dex
        bpl _loop               ; SCR_BYTES is below $8000
        #all8
        rts

; ARG+0 character. 10 or 13 starts a new line, 9 moves to the next multiple
; of 4, as oscar64's own conio does.
put_char
        lda ARG+0
emit
        cmp #10
        beq newline
        cmp #13
        beq newline
        cmp #9
        beq _tab
        sta cell
        #all16
        lda pos_y               ; pos_* are words with a zero high byte
        asl a
        asl a
        adc pos_y               ; y * 5, no carry possible
        asl a
        asl a
        asl a
        asl a                   ; y * 80
        adc pos_x
        asl a
        tax
        lda cell
        sta TEXT_ADDR,x
        lda color
        sta COLOR_ADDR,x
        #all8
        inc pos_x
        lda pos_x
        cmp #COLS
        bcs newline
        rts
_tab    lda #' '
        jsr emit
        lda pos_x
        and #3
        bne _tab
        rts

newline
        stz pos_x
        lda pos_y
        cmp #ROWS - 1
        bcs scroll
        inc pos_y
        rts

scroll
        phb
        #all16
        lda #SCR_BYTES - ROW_BYTES - 1
        ldx #<>TEXT_ADDR + ROW_BYTES
        ldy #<>TEXT_ADDR
        mvn #`TEXT_ADDR, #`TEXT_ADDR
        lda #SCR_BYTES - ROW_BYTES - 1
        ldx #<>COLOR_ADDR + ROW_BYTES
        ldy #<>COLOR_ADDR
        mvn #`COLOR_ADDR, #`COLOR_ADDR
        plb                     ; mvn left DBR at the text bank
        ldx #ROW_BYTES - 2
_blank  lda #$0020
        sta TEXT_ADDR + SCR_BYTES - ROW_BYTES,x
        lda color
        sta COLOR_ADDR + SCR_BYTES - ROW_BYTES,x
        dex
        dex
        bpl _blank
        #all8
        rts

; ARG+0 near address (2) of a NUL-terminated string
put_string
_next   lda (ARG)
        beq _done
        jsr emit
        inc ARG+0
        bne _next
        inc ARG+1
        bne _next
_done   rts

; Result in ARG+0 (2). One 16-bit read, so the interrupt cannot split it.
get_frames
        rep #$20
        .al
        lda frames
        sta ARG+0
        sep #$20
        .as
        rts

; Wait for the next start of frame. Returns at once if interrupts are off.
wait_frame
        lda flat_on
        beq _done
        lda frames
_wait   cmp frames
        beq _wait
_done   rts

; ------------------------------------------------------------------
; VGM: send OPL writes up to the next wait. ARG+0 song position (3), moved on;
; ARG+3 end of the song (3). Result in ARG+6 (2): samples to wait, 0 at the end.
; Commands for other chips are skipped; an unknown one ends the song.
; The chip wants 2.2 us between writes, and _get alone takes longer than that.
; ------------------------------------------------------------------
vgm_run
_next   lda ARG+0
        cmp ARG+3
        lda ARG+1
        sbc ARG+4
        lda ARG+2
        sbc ARG+5
        bcs _end
        jsr _get
        cmp #$5e                ; OPL3, lower half
        beq _low
        cmp #$5f                ; OPL3, upper half
        beq _high
        cmp #$61
        beq _wait
        cmp #$5a                ; OPL2
        beq _low
        cmp #$5b                ; OPL
        beq _low
        cmp #$62
        beq _60th
        cmp #$63
        beq _50th
        cmp #$67
        beq _block
        tax
        lsr a
        lsr a
        lsr a
        lsr a
        cmp #$7
        beq _short
        cmp #$8
        beq _dac
        tay
        lda _length,y
        cpx #$4f                ; the two that do not follow the table
        beq _one
        cpx #$50
        beq _one
        tay
        beq _end                ; $66, or unknown
_skip   jsr _get
        dey
        bne _skip
        bra _next
_one    jsr _get
        bra _next

_end    stz ARG+6
        stz ARG+7
        rts

_low    jsr _get
        sta OPL_LOW
        bra _data
_high   jsr _get
        sta OPL_HIGH
_data   jsr _get
        sta OPL_DATA
        bra _next

_wait   jsr _get
        sta ARG+6
        jsr _get
        sta ARG+7
        ora ARG+6
        beq _on
        rts
_on     jmp _next               ; no wait at all
_60th   lda #<735
        ldx #>735
        bra _set
_50th   lda #<882
        ldx #>882
        bra _set
_short  txa                     ; $70-$7f: 1 to 16
        and #$0f
        inc a
        ldx #0
        bra _set
_dac    txa                     ; $80-$8f: a sample for another chip, 0 to 15
        and #$0f
        beq _on
        ldx #0
_set    sta ARG+6
        stx ARG+7
        rts

_block  jsr _get                ; $67 $66 type, 4-byte size, data
        jsr _get
        jsr _get
        sta ARG+6
        jsr _get
        sta ARG+7
        jsr _get
        tax
        jsr _get
        cmp #0
        bne _end
        clc
        lda ARG+0
        adc ARG+6
        sta ARG+0
        lda ARG+1
        adc ARG+7
        sta ARG+1
        txa
        adc ARG+2
        bcs _end
        sta ARG+2
        jmp _next

_get    lda [ARG]
        inc ARG+0
        bne +
        inc ARG+1
        bne +
        inc ARG+2
+       rts

; bytes after the command, by its first digit; 0 ends the song
_length .byte 0, 0, 0, 1, 2, 2, 0, 0, 0, 0, 2, 2, 3, 3, 4, 4

; ------------------------------------------------------------------
flat_on .byte 0
frames  .word 0
line_next .word 0               ; list for the next frame, 0: none
line_at .word 0                 ; next entry in this frame
pos_x   .word 0
pos_y   .word 0
cell    .word 0                 ; character, attribute (always 0)
color   .byte 9, 3              ; background navy, foreground white

; B, G, R, pad
palette
        .byte $00, $00, $00, 0  ; 0 black
        .byte $ff, $ff, $00, 0  ; 1 cyan
        .byte $00, $80, $ff, 0  ; 2 orange
        .byte $ff, $ff, $ff, 0  ; 3 white
        .byte $00, $00, $ff, 0  ; 4 red
        .byte $00, $ff, $00, 0  ; 5 green
        .byte $00, $ff, $ff, 0  ; 6 yellow
        .byte $ff, $00, $00, 0  ; 7 blue
        .byte $80, $80, $80, 0  ; 8 grey
        .byte $30, $18, $08, 0  ; 9 navy
palette_end

font    .binary "font8x8.fnt"

        .cerror * > C_START, "driver overruns the C startup at $4000"
