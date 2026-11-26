; example of getting an input from the keyboard
; stroing in the keyboard register
; and then displaying the value

.ORIG x3000

START
    LDI R1, KBSR; check keyboard register
    BRzp START; loop if no key is pressed
    LDI R0, KBDR; load the ascii character

    OUT; display the character

    HALT

; data declarations
KBSR .FILL xFE00; keyboard status register
KBDR .FILL xFE02; keyboard data register

.END
