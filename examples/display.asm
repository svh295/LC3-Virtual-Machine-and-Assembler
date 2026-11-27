; program showing use of display data reg

.ORIG x3000
    LD R0, A; load the ascii value of A into R0

WAIT
    LDI R1, DSR; load display reg into R1
    BRzp WAIT; loop until display reg is ready

    STI R0, DDR; update display data reg

WAIT2
    LDI R1, DSR; should always check before displaying
    BRzp WAIT2

    LD R0, NEWLINE; load newline
    STI R0, DDR; update display

    HALT; end of program


; data declarations
A .FILL x41
NEWLINE .FILL x0A
DSR .FILL xFE04; display status register
DDR .FILL xFE06; display data register

.END