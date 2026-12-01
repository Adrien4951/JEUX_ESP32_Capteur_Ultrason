/*
 * ARCADE ULTRASON - carte Coro (STM32F303K8 + TFT 128x160 + capteur a ultrasons)
 *
 * Menu : la hauteur de la main choisit le jeu, le bouton bleu le lance.
 * Dans un jeu : la main pilote, le bouton de l'encodeur revient au menu.
 *
 * Fichiers :
 *  - common.h/.cpp : capteur (TIM7 + EXTI PA10), TIM6 30 Hz, boutons, dessin
 *  - flap.cpp      : FLAP    (oiseau entre les tuyaux)
 *  - car.cpp       : BOLIDE  (voiture qui evite les autres)
 *  - catch.cpp     : ATTRAPE (panier qui attrape les etoiles)
 */
#include "common.h"
#include "games.h"

namespace {

const uint16_t COL_BG   = RGB565( 20,  20,  40);
const uint16_t COL_HINT = RGB565(160, 160, 160);

const int NB_ITEMS = 3;
const char *const ITEMS[NB_ITEMS] = { "FLAP", "BOLIDE", "ATTRAPE" };

const int BOX_X    = 10;
const int BOX_Y0   = 36;
const int BOX_H    = 26;
const int BOX_STEP = 32;
const int HINT_Y   = 146;    // ligne de base de la premiere aide
const int BAND     = 100;    // largeur d'une zone de choix (unites arbitraires)
const int HYST     = 10;     // marge pour ne pas sauter entre deux choix

void drawItem(int i, bool selected)
{
	const int y = BOX_Y0 + i * BOX_STEP;
	const int w = W - 2 * BOX_X;
	if (selected) {
		Tft.fillRect(BOX_X, y, w, BOX_H, ST77XX_YELLOW);
		printCentered(ITEMS[i], y + 18, ST77XX_BLACK);
	} else {
		Tft.fillRect(BOX_X, y, w, BOX_H, COL_BG);
		Tft.drawRect(BOX_X, y, w, BOX_H, ST77XX_WHITE);
		printCentered(ITEMS[i], y + 18, ST77XX_WHITE);
	}
}

void drawHint(bool sensorOk)
{
	Tft.fillRect(0, HINT_Y - 12, W, 15, COL_BG);
	if (sensorOk) printCentered("Main : choisir", HINT_Y, COL_HINT);
	else          printCentered("capteur ?", HINT_Y, ST77XX_RED);
}

void drawMenu(int sel, bool sensorOk)
{
	Tft.fillScreen(COL_BG);
	printCentered("ARCADE", 22, ST77XX_YELLOW);
	for (int i = 0; i < NB_ITEMS; i++) drawItem(i, i == sel);
	drawHint(sensorOk);
	printCentered("Bleu : jouer", HINT_Y + 12, COL_HINT);
}

void launch(int sel)
{
	rndSeed(tick * 2654435761u ^ TIM7->CNT);   // l'instant de l'appui sert de graine
	setLed(false);
	switch (sel) {
		case 0:  flapRun();  break;
		case 1:  carRun();   break;
		default: catchRun(); break;
	}
}

} // namespace

int main()
{
	platformSetup();

	int  sel      = 0;
	bool sensorOk = sensorAlive();
	drawMenu(sel, sensorOk);

	while (true) {
		waitFrame();
		takeButtonB();

		// main proche = premier jeu, main loin = dernier jeu
		const int mm = readDistanceMm();
		if (mm >= 0) {
			const int p = mapDistance(mm, 0, NB_ITEMS * BAND - 1);
			if (p < sel * BAND - HYST || p >= (sel + 1) * BAND + HYST) {
				const int ns = p / BAND;
				if (ns != sel) {
					drawItem(sel, false);
					sel = ns;
					drawItem(sel, true);
				}
			}
		}

		const bool ok = sensorAlive();
		if (ok != sensorOk) {
			sensorOk = ok;
			drawHint(sensorOk);
		}

		if (takeButtonA()) {
			launch(sel);
			sensorOk = sensorAlive();
			drawMenu(sel, sensorOk);
		}
	}
}
