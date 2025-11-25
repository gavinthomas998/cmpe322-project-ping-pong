/* 
 * CMPE 322 - Final Project - Ping Pong
 * File:   ping-pong-game.c
 * Author: Gavin Thomas
 *
 * Created on November 10, 2025, 9:48 PM
 */

#include <stdio.h>
#include <stdlib.h>
#include <xc.h>
#include <sys/attribs.h>
#include <stdbool.h>

#pragma config FNOSC = FRCPLL        // Use Internal Fast RC oscillator with PLL
#pragma config POSCMOD = OFF         // Disable Primary Oscillator (we're using FRC)
#pragma config FPLLIDIV = DIV_2      // Divide FRC 8MHz by 2 -> 4MHz to PLL
#pragma config FPLLMUL = MUL_20      // Multiply by 20 -> 80MHz VCO
#pragma config FPLLODIV = DIV_2      // Divide by 2 -> 40MHz SYSCLK
#pragma config FPBDIV = DIV_1        // Peripheral Bus Clock = SYSCLK / 1 = 40MHz
#pragma config FWDTEN = OFF          // Disable Watchdog
#pragma config JTAGEN = OFF          // Disable JTAG to free up pins

#define sw0 PORTFbits.RF3
#define sw1 PORTFbits.RF5
#define sw2 PORTFbits.RF4
#define sw3 PORTDbits.RD15

#define player1_button PORTBbits.RB0
#define player2_button PORTBbits.RB8

/**
 * This is a variable to store all the BCD to 7-Segment display
 * hex numbers.  This way I can easily call digit_code[3] for
 * example and this will automatically give me the correct BCD
 * for the number 3.
 */
unsigned char digit_code[10] = {
    0x3F, // 0
    0x06, // 1
    0x5B, // 2
    0x4F, // 3
    0x66, // 4
    0x6D, // 5
    0x7D, // 6
    0x07, // 7
    0x7F, // 8
    0x67  // 9
};

const unsigned char led_mask[8] = {
    0x01, // LED0 (RA0)
    0x02, // LED1 (RA1)
    0x04, // LED2 (RA2)
    0x08, // LED3 (RA3)
    0x10, // LED4 (RA4)
    0x20, // LED5 (RA5)
    0x40, // LED6 (RA6)
    0x80  // LED7 (RA7)
};

volatile unsigned int playing = 0;

volatile unsigned int ball_position = 0;
volatile unsigned int ball_direction = 0;

volatile unsigned int player1_score = 0;
volatile unsigned int player2_score = 0;
volatile unsigned int current_display = 0;

void Timer2_Init(void);
void Timer3_Init(int ball_speed);
void set_led();
void show_digit(int digit);
void display_scores();
void activate_display(int display_id);
void deactivate_all_displays(void);

void Timer2_Init(void)
{
    T2CONbits.ON = 0;        // Disable until setup complete
    T2CONbits.TCS = 0;       // Use PBCLK (not external)
    T2CONbits.TCKPS = 0b110; // 1:64 Prescalar
    TMR2 = 0;                // Reset timer count
    PR2 = 625;               // 1 ms period at 40MHz PBCLK
    
    IPC2bits.T2IP = 2;       // Interrupt priority level 2
    IFS0bits.T2IF = 0;       // clear interrupt flag
    IEC0bits.T2IE = 1;       // enable interrupt
    T2CONbits.ON  = 1;       // turn on timer
}


// Interrupt Service Routine -- Used for Multiplexing
void __ISR(_TIMER_2_VECTOR, IPL2SOFT) Timer2ISR(void)
{
    current_display = (current_display + 1) & 0x03;
    display_scores();
    IFS0bits.T2IF = 0; // Clear interrupt
}


/*
 * Delay timer for incrementing ball position
 * Determines how fast the LED (ping pong ball) will move
 */
void Timer3_Init(int ball_speed) {
    T3CONbits.ON = 0;        // Disable until setup complete
    T3CONbits.TCS = 0;       // Use PBCLK (not external)
    T3CONbits.TCKPS = 0b111; // 1:64 Prescalar
    TMR3 = 0;                // Reset timer count
    PR3 = 15625*ball_speed;  // Whoever calls the timer has to say how fast the
                             // ball will move
    
//    IPC3bits.T3IP = 3;       // Interrupt priority level 2
//    IFS0bits.T3IF = 0;       // clear interrupt flag
//    IEC0bits.T3IE = 1;       // enable interrupt
//    T3CONbits.ON  = 1;       // turn on timer
}

/*
 * This function is used to reset the timer 3 count and flag
 * It then turns on timer3
 * Other functions calling this then monitor the interrupt flag to do things
 */
void delay_timer3() {
    TMR3 = 0;
    IFS0bits.T3IF = 0;
    T3CONbits.ON = 1;
    
}

/*
 * This just turns on the correct led based on the ping pong ball's position
 * ANDing it with 0xFFFFFF00 maintains the other PORT A pins states
 */
void set_led() {
    LATA = (LATA & 0xFFFFFF00) | led_mask[ball_position];
}

/*
 * 
 */
void check_scores() {
    int score_difference = player1_score - player2_score;
    if (player1_score > 10 && score_difference > 1) {
        // Player 1 WINS!!!!!!
    } 
    if (player2_score > 10 && score_difference < -1) {
        // Player 2 WINS!!!!!!
    }
}

/*
 * This is used to set which segments are activated based on what number we want
 * displayed
 */
void show_digit(int digit)
{
    unsigned char code = digit_code[digit];
    //Segment A
    LATGbits.LATG12 = (code & 0x01) ? 0 : 1;
    //Segment B
    LATAbits.LATA14 = (code & 0x02) ? 0 : 1;
    //Segment C
    LATDbits.LATD6  = (code & 0x04) ? 0 : 1;
    //Segment D
    LATGbits.LATG13 = (code & 0x08) ? 0 : 1;
    //Segment E
    LATGbits.LATG15 = (code & 0x10) ? 0 : 1;
    //Segment F
    LATDbits.LATD7  = (code & 0x20) ? 0 : 1;
    //Segment G
    LATDbits.LATD13 = (code & 0x40) ? 0 : 1;
}


/*
 * displays a 4-digit number
 * @param number is the whole number you want to display
 */
void display_scores()
{
    int digits[4];
    
    digits[0] = (player2_score / 1)  % 10;
    digits[1] = (player2_score / 10) % 10;
    digits[2] = (player1_score / 1)  % 10;
    digits[3] = (player1_score / 10) % 10;
    
    show_digit(digits[current_display]);
    activate_display(current_display);
}


/**
 * Method to allow us to choose which of the four displays will be turned on
 * @param display_id which display you want turned on 0-3 (right to left)
 */
void activate_display(int display_id)
{
    deactivate_all_displays();
    switch (display_id)
    {
        case 0: LATBbits.LATB12 = 0; break;
        case 1: LATBbits.LATB13 = 0; break;
        case 2: LATAbits.LATA9  = 0; break;
        case 3: LATAbits.LATA10 = 0; break;
        default: break;
    }
}


/**
 * Will deactivate all four displays
 */
void deactivate_all_displays(void)
{
    LATBbits.LATB12   = 1;
    LATBbits.LATB13   = 1;
    LATAbits.LATA9    = 1;
    LATAbits.LATA10   = 1;
}


/**
 * Initial setup to set inputs/outputs
 */
void setup(void)
{
    // 7 segments outputs
    TRISGbits.TRISG12 = 0;
    TRISAbits.TRISA14 = 0;
    TRISDbits.TRISD6  = 0;
    TRISGbits.TRISG13 = 0;
    TRISGbits.TRISG15 = 0;
    TRISDbits.TRISD7  = 0;
    TRISDbits.TRISD13 = 0;
    
    //Decimal
    TRISGbits.TRISG14 = 0;
    LATGbits.LATG14   = 1; // Decimal point is off
    
    // Digital Enables (anode)
    TRISBbits.TRISB12 = 0;
    TRISBbits.TRISB13 = 0;
    TRISAbits.TRISA9  = 0;
    TRISAbits.TRISA10 = 0;
    deactivate_all_displays();

    // Switches set to inputs
    TRISFbits.TRISF3  = 1;
    TRISFbits.TRISF5  = 1;
    TRISFbits.TRISF4  = 1;
    TRISDbits.TRISD15 = 1;
    TRISDbits.TRISD14 = 1;
    
    // LEDs are outputs
    TRISAbits.TRISA0 = 0;
    TRISAbits.TRISA1 = 0;
    TRISAbits.TRISA2 = 0;
    TRISAbits.TRISA3 = 0;
    TRISAbits.TRISA4 = 0;
    TRISAbits.TRISA5 = 0;
    TRISAbits.TRISA6 = 0;
    TRISAbits.TRISA7 = 0;
    // Turn off all LEDs
    LATAbits.LATA0 = 0;
    LATAbits.LATA1 = 0;
    LATAbits.LATA2 = 0;
    LATAbits.LATA3 = 0;
    LATAbits.LATA4 = 0;
    LATAbits.LATA5 = 0;
    LATAbits.LATA6 = 0;
    LATAbits.LATA7 = 0;
    
    // Buttons are inputs and not analog
    TRISBbits.TRISB0 = 1;
    TRISBbits.TRISB8 = 1;
    ANSELB = 0;
}


/*
 * 
 */
void main(void) {
    setup();
    
    INTCONbits.MVEC = 1;
    __builtin_enable_interrupts();
    
    Timer2_Init();

    while (1) {
        while (!playing) {
            // Set the ball speed.  There are four speeds
            // 0.1s, 0.2s, 0.3s, and 0.4s
            int ball_speed;
            if (sw0) {
                ball_speed = 1;
            } else if (sw1) {
                ball_speed = 2;
            } else if (sw2) {
                ball_speed = 3;
            } else {
                ball_speed = 4;
            }
            
            Timer3_Init(ball_speed);
            delay_timer3();
            while (!IFS0bits.T3IF);
            
            if (player1_button) {
                ball_position = 7;
                ball_direction = -1;
                playing = 1;
                set_led();
            } else if (player2_button) {
                ball_position = 0;
                ball_direction = 1;
                playing = 1;
                set_led();
            }
            
        }
        while (playing) {
            bool player2_hit = false;
            bool player1_hit = false;
            
            ball_position += ball_direction;
            set_led();
            
            delay_timer3();
            
            while (!IFS0bits.T3IF) {
//                if (player2_button) {
//                    if (ball_position == 0) {
//                        player2_hit = true;
//                        ball_direction = 1;
//                    } else if (ball_position == 1) {
//                        player2_hit = false;
//                        IFS0bits.T3IF = 1;
//                    }
//                }
//                if (player1_button) {
//                    if (ball_position == 7) {
//                        player1_hit = true;
//                        ball_direction = -1;
//                    } else if (ball_position == 6) {
//                        player1_hit = false;
//                        IFS0bits.T3IF = 1;
//                    }
//                }
                if (ball_position == 0 && player2_button) {
                    player2_hit = true;
                    ball_direction = 1;
                }
                if (ball_position == 7 && player1_button) {
                    player1_hit = true;
                    ball_direction = -1;
                }
            }
            T3CONbits.ON = 0;
            
            if (ball_position == 0 && !player2_hit) {
                player1_score += 1;
//                check_scores();
                playing = 0;
            } else if (ball_position == 7 && !player1_hit) {
                player2_score += 1;
//                check_scores();
                playing = 0;
            }
        }
    }
}
