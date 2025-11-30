#include <stdio.h>
#include <errno.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <liquid.h>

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
// rcosdesign(0.25, 8, 8, 'sqrt')

#define SYMBOLS 8
#define UPSAMPLE 8
#define NUMCOEF (SYMBOLS * UPSAMPLE + 1)

float rrc[NUMCOEF] = {
  0.007504464818227,
  0.006481521145889,
  0.003510953488631,
  -0.001068377313557,
  -0.006470339691226,
  -0.011568892013442,
  -0.015097986935427,
  -0.015913062938839,
  -0.013266144905360,
  -0.007037716305253,
  0.002129525029740,
  0.012836492995216,
  0.023091300542548,
  0.030619373229630,
  0.033278583749062,
  0.029512649918518,
  0.018761162045567,
  0.001743859779217,
  -0.019448522970231,
  -0.041495924283726,
  -0.060223982538513,
  -0.071171787103064,
  -0.070274325981436,
  -0.054555366186435,
  -0.022716800348125,
  0.024480011222630,
  0.084117355783095,
  0.151342677635320,
  0.219892170826390,
  0.282850539954136,
  0.333540581419975,
  0.366412133829485,
  0.377796652121628,
  0.366412133829485,
  0.333540581419975,
  0.282850539954136,
  0.219892170826390,
  0.151342677635320,
  0.084117355783095,
  0.024480011222630,
  -0.022716800348125,
  -0.054555366186435,
  -0.070274325981436,
  -0.071171787103064,
  -0.060223982538513,
  -0.041495924283726,
  -0.019448522970231,
  0.001743859779217,
  0.018761162045567,
  0.029512649918518,
  0.033278583749062,
  0.030619373229630,
  0.023091300542548,
  0.012836492995216,
  0.002129525029740,
  -0.007037716305253,
  -0.013266144905360,
  -0.015913062938839,
  -0.015097986935427,
  -0.011568892013442,
  -0.006470339691226,
  -0.001068377313557,
  0.003510953488631,
  0.006481521145889,
   0.007504464818227
};
  
#define NUMTAPS (SYMBOLS+1)
int symboltaps[NUMTAPS];

float rrcphase(int phase, float symbol) {
  int i;
  if (phase == 0) {
    for (i=NUMTAPS-1; i>0; i--)
      symboltaps[i] = symboltaps[i-1];
    symboltaps[0] = symbol;
    }
  
  float q = 0.0;
  int limit = (phase == 0) ? NUMTAPS : NUMTAPS - 1;
  for (i=0; i<limit; i++)
    q += symboltaps[i] * rrc[i * UPSAMPLE + phase + 1];
  
  return q;
}

int bpsksymbolgenerator() {
    return 1 - (rand() % 2)*2;
}

//--------- channel with symbol timing error --------------------
firinterp_rrrf chan;

void filter_init() {
  // create 16 interpolation samples from 3 symbols (2*1 + 1)
  chan = firinterp_rrrf_create_window(16,1);
}

float runchannel(float chan_in, int timing_error) {
  float y[16];
  firinterp_rrrf_execute(chan, chan_in, y);

  return y[timing_error % 16];
}

//--------- detector with timing error recovery --------------------

float itaps[NUMCOEF];
float mu = 0;  

float rx_rrc_out;

float zcted(int phase, float input) {
  int i;
  static float output;

  float result = 0.0;
  itaps[0] = input;
  for (i = 0; i< NUMCOEF; i++) 
    result += itaps[i] * rrc[i];
  for (i = NUMCOEF-1; i>0; i--) 
    itaps[i] = itaps[i-1];

  rx_rrc_out = result;
  
  static float prev_sample = 0;
  static float curr_sample = 0;
  static float zc_sample_0 = 0;
  static float zc_sample_1 = 0;
  static float zc_sample_2 = 0;
  float error;
  
  // downsample to two samples per symbol
  if ((phase == 0) || (phase == UPSAMPLE/2)) {
    // downsample values
    prev_sample = curr_sample;
    curr_sample = result;

    // linear interpolator
    float interpolated_value = curr_sample * mu + prev_sample * (1.0 - mu);
    
    if (phase == 0) 
      output = interpolated_value;

    // zero crossing error detector
    zc_sample_2 = zc_sample_1;
    zc_sample_1 = zc_sample_0;
    zc_sample_0 = interpolated_value;

    float sym_1 = (zc_sample_2 < 0) ? -1 : 1;
    float sym_0 = (zc_sample_0 < 0) ? -1 : 1;
    
    if (phase == 0) {
      error = zc_sample_1 * (sym_1 - sym_0);
      mu = mu + 0.01 * error;
    }    

    static int p = 0;
    p++;
    if ((p % 4096) == 0) {
      printf("mu %12.3f\n", mu);
    }
    
  }
  
  return output;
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

  static int channel_error = 0;
  
  int c = key_pressed();
  if (c == '1') {
    channel_error = (channel_error < 16) ? channel_error + 1 : channel_error;
    printf("Channel error %d\n", channel_error);
  } else if (c == '2') {
    channel_error = (channel_error > 0) ? channel_error - 1 : channel_error;
    printf("Channel error %d\n", channel_error);
  }
  
  int i;
  float tx_out;
  float chan_out;
  float rx_out;
  for (i=0; i<nframes; i++) {
    tx_out      = rrcphase((i % UPSAMPLE), bpsksymbolgenerator());
    chan_out    = runchannel(tx_out, channel_error);
    rx_out      = zcted((i % UPSAMPLE), chan_out);
    outleft[i]  = rx_out;
    outright[i] = rx_rrc_out;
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
  filter_init();
  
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
