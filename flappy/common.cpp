#include "common.h"
#include "exti.h"

int W = 128;
int H = 160;
volatile uint32_t tick = 0;

/* variables partagees avec les interruptions => volatile */
static volatile bool     btnA         = false;
static volatile bool     btnB         = false;
static volatile uint32_t echoUs       = 0;
static volatile bool     echoReady    = false;
static volatile bool     echoStarted  = false;
static volatile uint32_t lastEchoTick = 0;

static uint32_t rngState = 1;

/* =====================================================================
 *  Capteur a ultrasons
 * ===================================================================== */

// impulsion Trigger sur PA10 (~12 us), PA10 en sortie le moins longtemps possible
static void sendTrigger()
{
	EXTI->IMR &= ~EXTI_IMR_MR10;          // notre propre impulsion ne doit pas declencher l'EXTI
	echoStarted = false;

	digitalWrite(GPIOA, 10, 1);
	pinMode(GPIOA, 10, OUTPUT);
	const uint16_t t0 = TIM7->CNT;        // attente precise avec le chrono 1 us
	while ((uint16_t)(TIM7->CNT - t0) < 12) { }
	digitalWrite(GPIOA, 10, 0);
	pinMode(GPIOA, 10, INPUT);

	EXTI->PR = EXTI_PR_PR10;              // efface un eventuel front parasite
	EXTI->IMR |= EXTI_IMR_MR10;
}

// echo : appelee sur chaque front de PA10
extern "C" void EXTI15_10_IRQHandler(void)
{
	EXTI->PR = EXTI_PR_PR10;              // ecrire 1 pour effacer
	if (GPIOA->IDR & (1u << 10)) {        // front montant : debut de l'echo
		TIM7->CNT = 0;
		echoStarted = true;
	} else if (echoStarted) {             // front descendant : fin de l'echo
		echoUs = TIM7->CNT;
		echoReady = true;
		echoStarted = false;
		lastEchoTick = tick;
	}
}

static void setupSensor()
{
	// TIM7 : chronometre libre, 64 MHz / 64 = 1 MHz -> 1 tick = 1 us
	RCC->APB1ENR |= RCC_APB1ENR_TIM7EN;
	__asm("nop");
	TIM7->PSC = 64 - 1;
	TIM7->ARR = 0xFFFF;
	TIM7->EGR = TIM_EGR_UG;
	TIM7->SR  = 0;
	TIM7->CR1 |= TIM_CR1_CEN;

	pinMode(GPIOA, 10, INPUT);
	attachInterrupt(GPIOA, 10, CHANGE);    // les deux fronts
	NVIC_SetPriority(EXTI15_10_IRQn, 0);  // l'echo est prioritaire (precision)
}

int readDistanceMm()
{
	__disable_irq();
	const bool ready = echoReady;
	const uint32_t us = echoUs;
	echoReady = false;
	__enable_irq();
	if (!ready) return -1;
	if (us > 30000) return -1;            // > 5 m : mesure aberrante
	return (int)(us * 10 / 58);           // 58 us par cm
}

bool sensorAlive()
{
	return (tick - lastEchoTick) < 30;    // moins d'une seconde
}

int mapDistance(int mm, int outNear, int outFar)
{
	if (mm < DIST_MIN_MM) mm = DIST_MIN_MM;
	if (mm > DIST_MAX_MM) mm = DIST_MAX_MM;
	return outNear + (mm - DIST_MIN_MM) * (outFar - outNear) / (DIST_MAX_MM - DIST_MIN_MM);
}

/* =====================================================================
 *  TIM6 : 30 Hz
 * ===================================================================== */
extern "C" void TIM6_DAC1_IRQHandler(void)
{
	TIM6->SR &= ~TIM_SR_UIF;   // en premier (piege du flag efface trop tard)
	tick++;

	// boutons actifs a 0 (pull-up) ; lus a 30 Hz => anti-rebond naturel
	static bool wasA = false;
	static bool wasB = false;
	const bool a = (digitalRead(GPIOB, 1) == 0);
	const bool b = (digitalRead(GPIOB, 6) == 0);
	if (a && !wasA) btnA = true;
	if (b && !wasB) btnB = true;
	wasA = a;
	wasB = b;

	// une mesure toutes les 2 images (66 ms) : l'echo peut durer jusqu'a ~38 ms
	if ((tick & 1) == 0) sendTrigger();
}

static void setupTIM6()
{
	RCC->APB1ENR |= RCC_APB1ENR_TIM6EN;
	__asm("nop");
	// 64 MHz / 6400 = 10 kHz ; 10 kHz / 333 = 30 Hz
	TIM6->PSC = 6400 - 1;
	TIM6->ARR = 333 - 1;
	TIM6->CNT = 0;
	TIM6->EGR = TIM_EGR_UG;      // charge le PSC tout de suite
	TIM6->SR &= ~TIM_SR_UIF;     // UG a mis UIF a 1 : on l'efface
	TIM6->DIER |= TIM_DIER_UIE;
	NVIC_SetPriority(TIM6_DAC1_IRQn, 1);
	NVIC_EnableIRQ(TIM6_DAC1_IRQn);
	TIM6->CR1 |= TIM_CR1_CEN;
}

/* =====================================================================
 *  Materiel
 * ===================================================================== */
void platformSetup()
{
	Tft.setup();
	W = Tft.width();
	H = Tft.height();

	pinMode(GPIOB, 0, OUTPUT);          // LED verte
	pinMode(GPIOB, 1, INPUT_PULLUP);    // bouton bleu (a la masse si appuye)
	pinMode(GPIOB, 6, INPUT_PULLUP);    // bouton de l'encodeur

	setupSensor();
	setupTIM6();
}

void waitFrame()
{
	static uint32_t last = 0;
	while (tick == last) { }
	last = tick;
}

// lecture + remise a zero, sans etre coupe par une interruption
static bool takeFlag(volatile bool &flag)
{
	__disable_irq();
	const bool v = flag;
	flag = false;
	__enable_irq();
	return v;
}

bool takeButtonA() { return takeFlag(btnA); }
bool takeButtonB() { return takeFlag(btnB); }

void setLed(bool on) { digitalWrite(GPIOB, 0, on ? 1 : 0); }

/* =====================================================================
 *  Hasard (generateur congruentiel lineaire)
 * ===================================================================== */
void rndSeed(uint32_t s)
{
	rngState ^= s;
	if (rngState == 0) rngState = 1;
}

uint32_t rnd()
{
	rngState = rngState * 1103515245u + 12345u;
	return rngState >> 16;
}

int rndRange(int lo, int hi)
{
	return lo + (int)(rnd() % (uint32_t)(hi - lo + 1));
}

/* =====================================================================
 *  Dessin
 * ===================================================================== */
void fillRectClip(int x, int y, int w, int h, uint16_t c)
{
	if (x < 0) { w += x; x = 0; }
	if (x + w > W) w = W - x;
	if (y < HUD_H) { h -= HUD_H - y; y = HUD_H; }
	if (y + h > H) h = H - y;
	if (w <= 0 || h <= 0) return;
	Tft.fillRect(x, y, w, h, c);
}

void printCentered(const char *s, int y, uint16_t color)
{
	int len = 0;
	while (s[len]) len++;
	Tft.setTextColor(color);
	Tft.setCursor((W - len * FONT_W) / 2, y);
	Tft.print(s);
}

// "label" + nombre + suffixe -> chaine (sans printf, pour economiser la flash)
void makeLabel(char *out, const char *label, int v, const char *suffix)
{
	while (*label) *out++ = *label++;
	char tmp[8];
	int n = 0;
	if (v <= 0) tmp[n++] = '0';
	while (v > 0 && n < 8) { tmp[n++] = '0' + v % 10; v /= 10; }
	while (n) *out++ = tmp[--n];
	while (*suffix) *out++ = *suffix++;
	*out = 0;
}

void drawHud(const char *label1, int v1, const char *label2, int v2)
{
	char buf[20];
	Tft.setTextColor(ST77XX_WHITE);
	Tft.setTextCursor(0, 0);
	Tft.eraseText(10);
	makeLabel(buf, label1, v1);
	Tft.print(buf);
	Tft.setTextCursor(11, 0);
	Tft.eraseText(7);
	makeLabel(buf, label2, v2);
	Tft.print(buf);
}

bool gameOverScreen(int score, int &best)
{
	char buf[20];
	const bool record = score > best;
	if (record) best = score;
	setLed(true);

	Tft.fillRect(8, 40, W - 16, 88, ST77XX_BLACK);
	Tft.drawRect(8, 40, W - 16, 88, ST77XX_WHITE);
	printCentered("GAME OVER", 60, ST77XX_RED);
	makeLabel(buf, "Score : ", score);
	printCentered(buf, 78, ST77XX_WHITE);
	if (record) printCentered("Record !", 94, ST77XX_YELLOW);
	printCentered("Bleu : rejouer", 110, ST77XX_WHITE);
	printCentered("Encod. : menu", 123, ST77XX_WHITE);

	// on vide les appuis en attente, puis 0,5 s avant d'accepter un choix
	takeButtonA();
	takeButtonB();
	const uint32_t t0 = tick;
	while (true) {
		waitFrame();
		readDistanceMm();
		const bool a = takeButtonA();
		const bool b = takeButtonB();
		if (tick - t0 < 15) continue;
		if (a) { setLed(false); return true; }
		if (b) { setLed(false); return false; }
	}
}
