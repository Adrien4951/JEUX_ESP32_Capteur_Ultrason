/*
 * FLAP : l'oiseau suit la hauteur de la main, il faut passer entre les tuyaux.
 * main proche du capteur = oiseau en bas, main loin = oiseau en haut.
 */
#include "common.h"
#include "games.h"

namespace {

const uint16_t COL_SKY    = RGB565(110, 195, 230);
const uint16_t COL_PIPE   = RGB565( 60, 180,  60);
const uint16_t COL_GRASS  = RGB565( 40, 140,  40);
const uint16_t COL_GROUND = RGB565(200, 160,  80);
const uint16_t COL_BIRD   = RGB565(250, 220,  40);
const uint16_t COL_BEAK   = RGB565(250, 120,  30);

const int GROUND_H      = 12;
const int PIPE_W        = 18;
const int GAP_H         = 50;   // hauteur du passage entre deux tuyaux
const int PIPE_SPACING  = 80;   // distance entre deux tuyaux
const int NB_PIPES      = 2;
const int SPEED         = 2;    // pixels par image

const int BIRD_X        = 28;
const int BIRD_W        = 10;   // corps
const int BIRD_H        = 8;
const int BEAK_W        = 3;
const int BIRD_MAX_STEP = 6;    // deplacement maxi par image

struct Pipe {
	int  x;        // colonne de gauche
	int  gapTop;   // premiere ligne du passage
	bool scored;   // deja compte dans le score ?
};

Pipe pipes[NB_PIPES];
int  groundY;
int  birdY;
int  score;
int  best = 0;
HandControl hand;

// dessine les colonnes [x, x+w) d'un tuyau (partie haute et partie basse)
void drawPipeColumns(const Pipe &p, int x, int w)
{
	const int gapBottom = p.gapTop + GAP_H;
	fillRectClip(x, HUD_H, w, p.gapTop - HUD_H, COL_PIPE);
	fillRectClip(x, gapBottom, w, groundY - gapBottom, COL_PIPE);
}

// redessine le decor (ciel + tuyaux) dans un rectangle de la zone de jeu
void redrawBackground(int x, int y, int w, int h)
{
	if (y < HUD_H) { h -= HUD_H - y; y = HUD_H; }
	if (y + h > groundY) h = groundY - y;
	if (h <= 0) return;

	fillRectClip(x, y, w, h, COL_SKY);

	for (int i = 0; i < NB_PIPES; i++) {
		const Pipe &p = pipes[i];
		const int x0 = (x > p.x) ? x : p.x;
		const int x1 = (x + w < p.x + PIPE_W) ? x + w : p.x + PIPE_W;
		if (x0 >= x1) continue;
		// partie haute : [HUD_H, gapTop)
		int y0 = y;
		int y1 = (y + h < p.gapTop) ? y + h : p.gapTop;
		if (y0 < y1) fillRectClip(x0, y0, x1 - x0, y1 - y0, COL_PIPE);
		// partie basse : [gapTop+GAP_H, groundY)
		const int gapBottom = p.gapTop + GAP_H;
		y0 = (y > gapBottom) ? y : gapBottom;
		y1 = y + h;
		if (y0 < y1) fillRectClip(x0, y0, x1 - x0, y1 - y0, COL_PIPE);
	}
}

void drawBird(int y)
{
	Tft.fillRect(BIRD_X, y, BIRD_W, BIRD_H, COL_BIRD);
	Tft.fillRect(BIRD_X + BIRD_W - 3, y + 2, 2, 2, ST77XX_BLACK);   // oeil
	Tft.fillRect(BIRD_X + BIRD_W, y + 4, BEAK_W, 2, COL_BEAK);      // bec
}

// deplace l'oiseau en effacant seulement ce qui a change
void moveBird(int oldY, int newY)
{
	if (newY > oldY) {            // descend : on efface le haut de l'ancien
		int h = newY - oldY;
		if (h > BIRD_H) h = BIRD_H;
		redrawBackground(BIRD_X, oldY, BIRD_W, h);
	} else if (newY < oldY) {     // monte : on efface le bas de l'ancien
		int top = newY + BIRD_H;
		if (top < oldY) top = oldY;
		redrawBackground(BIRD_X, top, BIRD_W, oldY + BIRD_H - top);
	}
	redrawBackground(BIRD_X + BIRD_W, oldY, BEAK_W, BIRD_H);  // ancien bec
	drawBird(newY);
}

void drawScene()
{
	Tft.fillRect(0, 0, W, HUD_H, ST77XX_BLACK);
	Tft.fillRect(0, HUD_H, W, groundY - HUD_H, COL_SKY);
	Tft.fillRect(0, groundY, W, 3, COL_GRASS);
	Tft.fillRect(0, groundY + 3, W, H - groundY - 3, COL_GROUND);
}

int randomGapTop()
{
	return rndRange(HUD_H + 10, groundY - 10 - GAP_H);
}

void movePipes()
{
	for (int i = 0; i < NB_PIPES; i++) {
		Pipe &p = pipes[i];
		p.x -= SPEED;
		drawPipeColumns(p, p.x, SPEED);                                   // bord gauche : nouvelles colonnes
		fillRectClip(p.x + PIPE_W, HUD_H, SPEED, groundY - HUD_H, COL_SKY);  // bord droit : ciel

		// sorti a gauche : on le replace derriere l'autre tuyau
		if (p.x + PIPE_W <= 0) {
			int maxX = p.x;
			for (int j = 0; j < NB_PIPES; j++)
				if (pipes[j].x > maxX) maxX = pipes[j].x;
			p.x      = maxX + PIPE_SPACING;
			p.gapTop = randomGapTop();
			p.scored = false;
		}

		if (!p.scored && p.x + PIPE_W < BIRD_X) {
			p.scored = true;
			score++;
			drawHud("Score ", score, "Rec ", best);
		}
	}
}

bool collides()
{
	for (int i = 0; i < NB_PIPES; i++) {
		const Pipe &p = pipes[i];
		const bool overlapX = (BIRD_X + BIRD_W > p.x) && (BIRD_X < p.x + PIPE_W);
		const bool inGap    = (birdY >= p.gapTop) && (birdY + BIRD_H <= p.gapTop + GAP_H);
		if (overlapX && !inGap) return true;
	}
	return false;
}

// une partie ; renvoie le score, ou -1 si le joueur retourne au menu
int play()
{
	groundY = H - GROUND_H;
	birdY   = (HUD_H + groundY) / 2;
	hand.reset(birdY);
	score   = 0;
	// les tuyaux partent hors ecran a droite : ~2 s pour placer sa main
	for (int i = 0; i < NB_PIPES; i++) {
		pipes[i].x      = W + 20 + i * PIPE_SPACING;
		pipes[i].gapTop = randomGapTop();
		pipes[i].scored = false;
	}
	drawScene();
	drawHud("Score ", score, "Rec ", best);
	drawBird(birdY);

	while (true) {
		waitFrame();
		if (takeButtonB()) return -1;
		takeButtonA();

		const int mm   = readDistanceMm();
		const int newY = hand.update(mm, groundY - BIRD_H, HUD_H, BIRD_MAX_STEP);

		movePipes();            // tuyaux d'abord, l'oiseau par-dessus
		moveBird(birdY, newY);
		birdY = newY;

		if (collides()) return score;
	}
}

} // namespace

void flapRun()
{
	while (true) {
		const int s = play();
		if (s < 0) return;
		if (!gameOverScreen(s, best)) return;
	}
}
