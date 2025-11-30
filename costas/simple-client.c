#include <stdio.h>
#include <errno.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

//--------- keyboard --------------------

#include <termios.h>
#include <fcntl.h>

void init_keyboard() {
    struct termios term;
    tcgetattr(STDIN_FILENO, &term);
    term.c_lflag &= ~(ICANON | ECHO);
    tcsetattr(STDIN_FILENO, TCSANOW, &term);
    fcntl(STDIN_FILENO, F_SETFL, O_NONBLOCK); // Set non-blocking read
}

void reset_keyboard() {
    struct termios term;
    tcgetattr(STDIN_FILENO, &term);
    term.c_lflag |= ICANON | ECHO;
    tcsetattr(STDIN_FILENO, TCSANOW, &term);
}

int key_pressed() {
    int ch = getchar();
    if (ch != EOF) {
      // ungetc(ch, stdin); // Put it back for later use
        return ch;
    }
    return 0;
}

//--------- modulator --------------------
// rcosdesign(0.25, 8, 16, 'sqrt')

#define SYMBOLS 8
#define UPSAMPLE 16
#define NUMCOEF (SYMBOLS * UPSAMPLE + 1)

float rrc[NUMCOEF] = {
  0.005306532902348,
  0.005119057602310,
  0.004583192279666,
  0.003697900294226,
  0.002482654080912,
  0.000977924305924,
  -0.000755467512186,
  -0.002638171601269,
  -0.004575285685591,
  -0.006460398953618,
  -0.008180557521428,
  -0.009621947229849,
  -0.010676039714047,
  -0.011245908267729,
  -0.011252393622658,
  -0.010639788353864,
  -0.009380713499599,
  -0.007479882679334,
  -0.004976487202726,
  -0.001944989243699,
  0.001505822854848,
  0.005235585389964,
  0.009076899429847,
  0.012841554947301,
  0.016328245791680,
  0.019331499486057,
  0.021651472213935,
  0.023104198911000,
  0.023531844559923,
  0.022812478384169,
  0.020868889603920,
  0.017675982755383,
  0.013266332255869,
  0.007733538832199,
  0.001233112489650,
  -0.006019295217021,
  -0.013752376690864,
  -0.021646321065993,
  -0.029342463834342,
  -0.036455146093459,
  -0.042585387844690,
  -0.047335885078599,
  -0.050326764017067,
  -0.051211471804884,
  -0.049692154209991,
  -0.045533869477425,
  -0.038577014174921,
  -0.028747391205236,
  -0.016063430424859,
  -0.000640175585633,
  0.017310226398451,
  0.037481661489490,
  0.059480792692547,
  0.082837248042572,
  0.107016944959302,
  0.131438110596545,
  0.155489440982491,
  0.178549746247815,
  0.200008359432622,
  0.219285545537340,
  0.235852137686671,
  0.249247649222205,
  0.259096163561593,
  0.265119385735126,
  0.267146347333246,
  0.265119385735126,
  0.259096163561593,
  0.249247649222205,
  0.235852137686671,
  0.219285545537340,
  0.200008359432622,
  0.178549746247815,
  0.155489440982491,
  0.131438110596545,
  0.107016944959302,
  0.082837248042572,
  0.059480792692547,
  0.037481661489490,
  0.017310226398451,
  -0.000640175585633,
  -0.016063430424859,
  -0.028747391205236,
  -0.038577014174921,
  -0.045533869477425,
  -0.049692154209991,
  -0.051211471804884,
  -0.050326764017067,
  -0.047335885078599,
  -0.042585387844690,
  -0.036455146093459,
  -0.029342463834342,
  -0.021646321065993,
  -0.013752376690864,
  -0.006019295217021,
  0.001233112489650,
  0.007733538832199,
  0.013266332255869,
  0.017675982755383,
  0.020868889603920,
  0.022812478384169,
  0.023531844559923,
  0.023104198911000,
  0.021651472213935,
  0.019331499486057,
  0.016328245791680,
  0.012841554947301,
  0.009076899429847,
  0.005235585389964,
  0.001505822854848,
  -0.001944989243699,
  -0.004976487202726,
  -0.007479882679334,
  -0.009380713499599,
  -0.010639788353864,
  -0.011252393622658,
  -0.011245908267729,
  -0.010676039714047,
  -0.009621947229849,
  -0.008180557521428,
  -0.006460398953618,
  -0.004575285685591,
  -0.002638171601269,
  -0.000755467512186,
  0.000977924305924,
  0.002482654080912,
  0.003697900294226,
  0.004583192279666,
  0.005119057602310,
   0.005306532902348
};

float coefcos[NUMCOEF];
float coefsin[NUMCOEF];

void modulatefs4_cos() {
    int i;
    float carrier[4] = {1.0f, 0.0f, -1.0f, 0.0f};
    for (i = 0; i<NUMCOEF; i++)
        coefcos[i] = rrc[i] * carrier[i % 4];
}

void modulatefs4_sin() {
    int i;
    float carrier[4] = {0.0f, 1.0f, 0.0f, -1.0f};
    for (i = 0; i<NUMCOEF; i++)
        coefsin[i] = rrc[i] * carrier[i % 4];
}

  
#define NUMTAPS (SYMBOLS+1)
int symboltaps[NUMTAPS];
float *currentcoef = coefcos;

float rrcphase(int phase, float symbol) {
  int i;
  if (phase == 0) {
    for (i=NUMTAPS-1; i>0; i--)
      symboltaps[i] = symboltaps[i-1];
    symboltaps[0] =symbol;
    }
  
  float q = 0.0;
  int limit = (phase == 0) ? NUMTAPS : NUMTAPS - 1;
  for (i=0; i<limit; i++)
    q += symboltaps[i] * currentcoef[i * UPSAMPLE + phase + 1];
  
  return q;
}

int bpsksymbolgenerator() {
    return 1 - (rand() % 2)*2;
}

//--------- demodulator --------------------
// rcosdesign(0.25, 8, 16, 'sqrt')

float qtaps[NUMCOEF];
float itaps[NUMCOEF];
float phi = 0.0;

float costasfilter(float input) {
  int i;
  float qresult = 0.0;
  float iresult = 0.0;

  static unsigned carrier = 0;
  carrier = (carrier + 1) & 3;

  float carriercos = cosf(carrier * M_PI / 2.0 + phi);
  float carriersin = sinf(carrier * M_PI / 2.0 + phi);

  itaps[0] = input * carriercos;
  qtaps[0] = input * carriersin;

  for (i = 0; i< NUMCOEF; i++) {
    qresult += qtaps[i] * rrc[i];
    iresult += itaps[i] * rrc[i];
  }

  for (i = NUMCOEF-1; i>0; i--) {
    qtaps[i] = qtaps[i-1];
    itaps[i] = itaps[i-1];
  }
  
  float error = qresult * iresult;
  phi = phi - 0.05f * error;
  
  return iresult;
}



//--------- real time signal processing loop

#include <jack/jack.h>

jack_port_t *input_port_left;
jack_port_t *output_port_left;
jack_port_t *input_port_right;
jack_port_t *output_port_right;
jack_client_t *client;

int leftchansel  = 0;
int rightchansel = 0;
int zerophase = 0;

int process (jack_nframes_t nframes, void *arg) {
  jack_default_audio_sample_t *inleft, *outleft;
  jack_default_audio_sample_t *inright, *outright;

  inleft   = jack_port_get_buffer (input_port_left,   nframes);
  outleft  = jack_port_get_buffer (output_port_left,  nframes);
  inright  = jack_port_get_buffer (input_port_right,  nframes);
  outright = jack_port_get_buffer (output_port_right, nframes);

  int c = key_pressed();
  if (c == 'c') {
    currentcoef = coefcos;
    printf("Modulator using Cosine Set\n");
  } else if (c == 's') {
    currentcoef = coefsin;
    printf("Modulator using Sine Set\n");
  } else if (c == 'l') {
    leftchansel = 1 - leftchansel;
    if (leftchansel == 0)
      printf("left channel showing modulator output\n");
    else
      printf("left channel showing demodulator i-branch\n");
  } else if (c == 'r') {
    rightchansel = 1 - rightchansel;
    if (rightchansel == 0)
      printf("right channel showing symbol sync\n");
    else
      printf("right channel showing costas phase\n");
  } else if (c == 'z') {
    zerophase = 1 - zerophase;
    if (zerophase)
      printf("costas loop disabled - force phase 0\n");
    else
      printf("costas loop enabled\n");
  }
  
  if (zerophase) 
    phi = 0;

  int i;
  float channel, ibranch;
  for (i=0; i<nframes; i++) {
    channel = rrcphase((i % UPSAMPLE), bpsksymbolgenerator());
    ibranch = costasfilter(channel);
    outleft[i] = leftchansel ? channel : ibranch;      
    outright[i] = rightchansel ? phi : ((i % UPSAMPLE) == 0);
  }
  
  return 0;
}

void jack_shutdown (void *arg) {
  exit (1);
}

int main (int argc, char *argv[]) {
  const char **ports;
  const char *client_name = "simple";
  const char *server_name = NULL;
  jack_options_t options = JackNullOption;
  jack_status_t status;

  client = jack_client_open (client_name, options, &status, server_name);
  if (client == NULL) {
    fprintf (stderr, "jack_client_open() failed, status = 0x%2.0x\n", status);
    if (status & JackServerFailed) {
      fprintf (stderr, "Unable to connect to JACK server\n");
    }
    exit (1);
  }
  if (status & JackServerStarted) {
    fprintf (stderr, "JACK server started\n");
  }
  if (status & JackNameNotUnique) {
    client_name = jack_get_client_name(client);
    fprintf (stderr, "unique name `%s' assigned\n", client_name);
  }

  init_keyboard();
  modulatefs4_cos();
  modulatefs4_sin();
  
  jack_set_process_callback (client, process, 0);
  jack_on_shutdown (client, jack_shutdown, 0);

  printf ("engine sample rate: %" PRIu32 "\n", jack_get_sample_rate (client));

  input_port_left = jack_port_register (client, "input_left",
                                   JACK_DEFAULT_AUDIO_TYPE,
                                   JackPortIsInput, 0);
  output_port_left = jack_port_register (client, "output_left",
                                    JACK_DEFAULT_AUDIO_TYPE,
                                    JackPortIsOutput, 0);
  input_port_right = jack_port_register (client, "input_right",
                                   JACK_DEFAULT_AUDIO_TYPE,
                                   JackPortIsInput, 0);
  output_port_right = jack_port_register (client, "output_right",
                                    JACK_DEFAULT_AUDIO_TYPE,
                                    JackPortIsOutput, 0);

  if ((input_port_left == NULL) || (output_port_left == NULL) ||
      (input_port_right == NULL) || (output_port_right == NULL)) {
    fprintf(stderr, "no more JACK ports available\n");
    exit (1);
  }

  if (jack_activate (client)) {
    fprintf (stderr, "cannot activate client");
    exit (1);
  }

  while (1)
    sleep(10);

  jack_client_close (client);
  
  exit (0);
}
