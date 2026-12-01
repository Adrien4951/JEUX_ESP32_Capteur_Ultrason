/*
 * Socle commun aux jeux : ecran, boutons, capteur a ultrasons, dessin.
 *
 *  - TIM6 : interruption a 30 Hz (une image par tick), lecture des boutons,
 *           Trigger du capteur une image sur deux (15 mesures/s).
 *  - TIM7 : chronometre libre a 1 us (largeur de l'echo).
 *  - EXTI10 (PA10) sur les deux fronts : mesure de l'echo.
 */
#ifndef COMMON_H
#define COMMON_H

#include "stm32f3xx.h"
#include "tft.h"
#include "pinAccess.h"

/* couleur 565 : 5 bits rouge, 6 vert, 5 bleu */
#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

static const int HUD_H       = 18;    // bandeau du score en haut de l'ecran
static const int FONT_W      = 7;     // largeur d'un caractere (police de tft.cpp)
static const int DIST_MIN_MM = 50;    // main a 5 cm  : position "proche"
static const int DIST_MAX_MM = 350;   // main a 35 cm : position "loin"

extern int W, H;                      // taille de l'ecran (128 x 160)
extern volatile uint32_t tick;        // nombre d'images depuis le demarrage

/* ---------- materiel ---------- */
void platformSetup();                 // TFT, LED, boutons, capteur, TIM6
void waitFrame();                     // attend l'image suivante (30 Hz)
bool takeButtonA();                   // bouton bleu (PB1) : valider / rejouer
bool takeButtonB();                   // bouton encodeur (PB6) : retour au menu
int  readDistanceMm();                // nouvelle mesure en mm, ou -1 si aucune
bool sensorAlive();                   // un echo recu dans la derniere seconde ?
void setLed(bool on);                 // LED verte PB0

/* distance -> valeur entre outNear (main proche) et outFar (main loin) */
int  mapDistance(int mm, int outNear, int outFar);

/* ---------- hasard ---------- */
void     rndSeed(uint32_t s);
uint32_t rnd();
int      rndRange(int lo, int hi);    // bornes incluses

/* ---------- dessin ---------- */
void fillRectClip(int x, int y, int w, int h, uint16_t c);   // coupe a la zone de jeu
void printCentered(const char *s, int y, uint16_t color);     // y = ligne de base
void makeLabel(char *out, const char *label, int v, const char *suffix = "");
void drawHud(const char *label1, int v1, const char *label2, int v2);

/* ecran de fin : renvoie true pour rejouer (bleu), false pour le menu (encodeur) */
bool gameOverScreen(int score, int &best);

/* position pilotee par la main, lissee (le capteur est un peu bruite) */
struct HandControl {
	int value;
	int target;

	void reset(int v) { value = target = v; }

	int update(int mm, int outNear, int outFar, int maxStep)
	{
		if (mm >= 0) target = mapDistance(mm, outNear, outFar);
		int step = (target - value) / 2;
		if (step == 0 && target != value) step = (target > value) ? 1 : -1;
		if (step >  maxStep) step =  maxStep;
		if (step < -maxStep) step = -maxStep;
		value += step;
		return value;
	}
};

#endif
