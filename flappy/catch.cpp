/*
 * ATTRAPE : des etoiles et des bombes tombent du ciel.
 * La main deplace le panier de gauche (main proche) a droite (main loin).
 *  - etoile attrapee : +1 point
 *  - etoile ratee    : -1 vie
 *  - bombe attrapee  : -1 vie
 * 3 vies ; la chute accelere avec le score.
 */
#include "common.h"
#include "games.h"

namespace {

const uint16_t COL_BG     = RGB565( 15,  15,  50);
const uint16_t COL_PADDLE = RGB565(250, 150,  40);
const uint16_t COL_STAR   = RGB565(250, 230,  40);
const uint16_t COL_BOMB   = RGB565(230,  40,  40);

const int PAD_W       = 26;
const int PAD_H       = 5;
const int OBJ         = 7;     // taille d'un objet (carre)
const int MAX_OBJ     = 4;
const int START_LIVES = 3;
const int MAX_V       = 4;     // vitesse de chute maxi (doit rester < OBJ + PAD_H)

struct Object {
	bool on;
	bool bomb;
	int  x, y;
	int  v;        // vitesse de chute (pixels par image)
};

Object objs[MAX_OBJ];
int padX, padY;
int score;
int best = 0;
int lives;
int spawnTimer;
HandControl hand;

void drawObject(const Object &o)
{
	fillRectClip(o.x, o.y, OBJ, OBJ, COL_BG);
	if (o.bomb) {
		fillRectClip(o.x + 1, o.y + 1, OBJ - 2, OBJ - 2, COL_BOMB);
		fillRectClip(o.x + 3, o.y, 1, 1, ST77XX_WHITE);           // meche
	} else {
		fillRectClip(o.x, o.y + 2, OBJ, 3, COL_STAR);              // etoile en croix
		fillRectClip(o.x + 2, o.y, 3, OBJ, COL_STAR);
	}
}

void spawn(int level)
{
	for (int i = 0; i < MAX_OBJ; i++) {
		Object &o = objs[i];
		if (o.on) continue;
		int bombChance = 25 + 3 * level;
		if (bombChance > 50) bombChance = 50;
		o.on   = true;
		o.bomb = (int)(rnd() % 100) < bombChance;
		o.x    = rndRange(0, W - OBJ);
		o.y    = HUD_H - OBJ;
		o.v    = 1 + level / 2 + (int)(rnd() % 2);
		if (o.v > MAX_V) o.v = MAX_V;
		return;
	}
}

// une partie ; renvoie le score, ou -1 si le joueur retourne au menu
int play()
{
	padY  = H - 10;
	padX  = (W - PAD_W) / 2;
	hand.reset(padX);
	score = 0;
	lives = START_LIVES;
	spawnTimer = 40;      // ~1,3 s pour placer sa main
	for (int i = 0; i < MAX_OBJ; i++) objs[i].on = false;

	Tft.fillRect(0, 0, W, HUD_H, ST77XX_BLACK);
	Tft.fillRect(0, HUD_H, W, H - HUD_H, COL_BG);
	drawHud("Score ", score, "Vies ", lives);

	while (true) {
		waitFrame();
		if (takeButtonB()) return -1;
		takeButtonA();
		const int mm    = readDistanceMm();
		const int level = score / 8;
		bool hudChanged = false;

		// 1. les objets tombent
		for (int i = 0; i < MAX_OBJ; i++) {
			Object &o = objs[i];
			if (!o.on) continue;
			fillRectClip(o.x, o.y, OBJ, (o.v < OBJ) ? o.v : OBJ, COL_BG);   // bande liberee
			o.y += o.v;

			const bool caught = (o.y + OBJ >= padY) && (o.y < padY + PAD_H) &&
			                    (o.x + OBJ > padX) && (o.x < padX + PAD_W);
			if (caught) {
				fillRectClip(o.x, o.y, OBJ, OBJ, COL_BG);
				o.on = false;
				if (o.bomb) lives--; else score++;
				hudChanged = true;
			} else if (o.y >= H) {                 // tombe hors de l'ecran
				o.on = false;
				if (!o.bomb) { lives--; hudChanged = true; }
			}
		}

		// 2. le panier suit la main : on efface la bande liberee sur le cote
		const int nx = hand.update(mm, 0, W - PAD_W, 8);
		if (nx > padX) {
			const int w = (nx - padX < PAD_W) ? nx - padX : PAD_W;
			fillRectClip(padX, padY, w, PAD_H, COL_BG);
		} else if (nx < padX) {
			int left = nx + PAD_W;
			if (left < padX) left = padX;
			fillRectClip(left, padY, padX + PAD_W - left, PAD_H, COL_BG);
		}
		padX = nx;

		// 3. nouvel objet de temps en temps (de plus en plus souvent)
		if (--spawnTimer <= 0) {
			spawn(level);
			spawnTimer = 28 - 2 * level;
			if (spawnTimer < 10) spawnTimer = 10;
		}

		// 4. dessin : objets puis panier par-dessus
		for (int i = 0; i < MAX_OBJ; i++)
			if (objs[i].on) drawObject(objs[i]);
		fillRectClip(padX, padY, PAD_W, PAD_H, COL_PADDLE);

		if (hudChanged) drawHud("Score ", score, "Vies ", (lives > 0) ? lives : 0);
		if (lives <= 0) return score;
	}
}

} // namespace

void catchRun()
{
	while (true) {
		const int s = play();
		if (s < 0) return;
		if (!gameOverScreen(s, best)) return;
	}
}
