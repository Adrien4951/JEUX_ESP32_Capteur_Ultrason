/*
 * BOLIDE : une route vue de dessus, les voitures arrivent d'en haut.
 * La main deplace la voiture bleue de gauche (main proche) a droite (main loin).
 * Chaque voiture evitee rapporte un point ; la vitesse augmente avec le score.
 */
#include "common.h"
#include "games.h"

namespace {

const uint16_t COL_GRASS  = RGB565( 40, 150,  40);
const uint16_t COL_ROAD   = RGB565( 90,  90,  90);
const uint16_t COL_LINE   = ST77XX_WHITE;
const uint16_t COL_PLAYER = RGB565( 40, 120, 250);
const uint16_t COL_GLASS  = RGB565( 30,  30,  60);
const uint16_t OBS_COLORS[] = {
	RGB565(230,  40,  40),
	RGB565(250, 200,   0),
	RGB565(240, 240, 240),
	RGB565(200,  60, 220),
};
const int NB_OBS_COLORS = sizeof(OBS_COLORS) / sizeof(OBS_COLORS[0]);

const int ROAD_L      = 14;    // premiere colonne de la route
const int ROAD_R      = 114;   // premiere colonne apres la route
const int BORDER_W    = 2;     // bande blanche au bord de la route
const int LINE_W      = 2;
const int LINE_X[]    = { 46, 80 };   // lignes pointillees entre les voies
const int NB_LINES    = sizeof(LINE_X) / sizeof(LINE_X[0]);
const int DASH_LEN    = 12;
const int DASH_PERIOD = 24;

const int CAR_W       = 12;
const int CAR_H       = 20;
const int CAR_MIN_X   = ROAD_L + BORDER_W;
const int CAR_MAX_X   = ROAD_R - BORDER_W - CAR_W;
const int MAX_OBS     = 4;
const int MAX_SPEED   = 6;

struct Obstacle {
	bool     on;
	int      x, y;
	uint16_t color;
};

Obstacle obs[MAX_OBS];
int playerX, playerY;
int score;
int best = 0;
int speed;          // pixels par image
int spawnTimer;     // images avant la prochaine voiture
int lineOffset;     // decalage des pointilles (defilement)
HandControl hand;

void drawCar(int x, int y, uint16_t body)
{
	fillRectClip(x, y, CAR_W, CAR_H, ST77XX_BLACK);              // roues / contour
	fillRectClip(x + 2, y + 1, CAR_W - 4, CAR_H - 2, body);      // carrosserie
	fillRectClip(x + 3, y + 5, CAR_W - 6, 4, COL_GLASS);         // pare-brise
}

// pointilles redessines a chaque image : ils defilent et reparent la route
void drawLaneLines()
{
	for (int l = 0; l < NB_LINES; l++) {
		for (int y = HUD_H - DASH_PERIOD + lineOffset; y < H; y += DASH_PERIOD) {
			fillRectClip(LINE_X[l], y, LINE_W, DASH_LEN, COL_LINE);
			fillRectClip(LINE_X[l], y + DASH_LEN, LINE_W, DASH_PERIOD - DASH_LEN, COL_ROAD);
		}
	}
}

void drawScene()
{
	Tft.fillRect(0, 0, W, HUD_H, ST77XX_BLACK);
	Tft.fillRect(0, HUD_H, ROAD_L, H - HUD_H, COL_GRASS);
	Tft.fillRect(ROAD_R, HUD_H, W - ROAD_R, H - HUD_H, COL_GRASS);
	Tft.fillRect(ROAD_L, HUD_H, ROAD_R - ROAD_L, H - HUD_H, COL_ROAD);
	Tft.fillRect(ROAD_L, HUD_H, BORDER_W, H - HUD_H, COL_LINE);
	Tft.fillRect(ROAD_R - BORDER_W, HUD_H, BORDER_W, H - HUD_H, COL_LINE);
}

void spawn()
{
	for (int i = 0; i < MAX_OBS; i++) {
		if (obs[i].on) continue;
		obs[i].on    = true;
		obs[i].x     = rndRange(CAR_MIN_X, CAR_MAX_X);
		obs[i].y     = HUD_H - CAR_H;          // juste au-dessus de la zone visible
		obs[i].color = OBS_COLORS[rnd() % NB_OBS_COLORS];
		return;
	}
}

bool hit(const Obstacle &o)
{
	return (o.x < playerX + CAR_W) && (o.x + CAR_W > playerX) &&
	       (o.y < playerY + CAR_H) && (o.y + CAR_H > playerY);
}

// une partie ; renvoie le score, ou -1 si le joueur retourne au menu
int play()
{
	playerY    = H - CAR_H - 6;
	playerX    = (CAR_MIN_X + CAR_MAX_X) / 2;
	hand.reset(playerX);
	score      = 0;
	speed      = 2;
	spawnTimer = 45;      // ~1,5 s pour placer sa main
	lineOffset = 0;
	for (int i = 0; i < MAX_OBS; i++) obs[i].on = false;

	drawScene();
	drawHud("Score ", score, "Rec ", best);

	while (true) {
		waitFrame();
		if (takeButtonB()) return -1;
		takeButtonA();
		const int mm = readDistanceMm();

		// 1. les voitures descendent : on efface la bande liberee en haut
		for (int i = 0; i < MAX_OBS; i++) {
			Obstacle &o = obs[i];
			if (!o.on) continue;
			fillRectClip(o.x, o.y, CAR_W, (speed < CAR_H) ? speed : CAR_H, COL_ROAD);
			o.y += speed;
			if (o.y >= H) {                       // evitee !
				o.on = false;
				score++;
				speed = 2 + score / 10;
				if (speed > MAX_SPEED) speed = MAX_SPEED;
				drawHud("Score ", score, "Rec ", best);
			}
		}

		// 2. le joueur suit la main : on efface la bande liberee sur le cote
		const int nx = hand.update(mm, CAR_MIN_X, CAR_MAX_X, 5);
		if (nx > playerX) {
			const int w = (nx - playerX < CAR_W) ? nx - playerX : CAR_W;
			fillRectClip(playerX, playerY, w, CAR_H, COL_ROAD);
		} else if (nx < playerX) {
			int left = nx + CAR_W;
			if (left < playerX) left = playerX;
			fillRectClip(left, playerY, playerX + CAR_W - left, CAR_H, COL_ROAD);
		}
		playerX = nx;

		// 3. les pointilles defilent (et reparent ce qu'on vient d'effacer)
		lineOffset = (lineOffset + speed) % DASH_PERIOD;
		drawLaneLines();

		// 4. nouvelle voiture de temps en temps (de plus en plus souvent)
		if (--spawnTimer <= 0) {
			spawn();
			spawnTimer = 34 - score;
			if (spawnTimer < 14) spawnTimer = 14;   // garde toujours un ecart entre deux voitures
		}

		// 5. dessin des voitures par-dessus la route
		for (int i = 0; i < MAX_OBS; i++)
			if (obs[i].on) drawCar(obs[i].x, obs[i].y, obs[i].color);
		drawCar(playerX, playerY, COL_PLAYER);

		// 6. accident ?
		for (int i = 0; i < MAX_OBS; i++)
			if (obs[i].on && hit(obs[i])) return score;
	}
}

} // namespace

void carRun()
{
	while (true) {
		const int s = play();
		if (s < 0) return;
		if (!gameOverScreen(s, best)) return;
	}
}
