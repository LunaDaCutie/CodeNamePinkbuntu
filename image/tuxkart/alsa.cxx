// PLIB plays sound through /dev/dsp, which Ubuntu no longer has. This takes the
// place of that part (slDSP) and plays through ALSA, so PipeWire gets it too.
#include <unistd.h>
#include <alsa/asoundlib.h>
#include <plib/sl.h>

static snd_pcm_t *pcm;
static snd_pcm_uframes_t buffer_size;
static const int chunk = 1024; // the scheduler writes this many bytes at a time

static void quiet ( const char *, int, const char *, int, const char *, ... ) {}

// The scheduler only ever asks for 8 bits, mono: one byte is one sample.
void slDSP::open ( const char *, int _rate, int, int )
{
  fd = -1 ;
  stereo = SL_FALSE ;
  bps = 8 ;
  rate = _rate ;
  error = SL_TRUE ;

  snd_lib_error_set_handler ( quiet ) ;

  // PipeWire starts with the first program that plays something, and that may
  // be this one. Give it up to three seconds.
  int e = 0 ;

  for ( int i = 0 ; i < 15 ; i++ )
  {
    snd_pcm_uframes_t period ;

    if ( ( e = snd_pcm_open ( & pcm, "default", SND_PCM_STREAM_PLAYBACK,
                              SND_PCM_NONBLOCK ) ) < 0 )
      pcm = NULL ;
    else
    if ( ( e = snd_pcm_set_params ( pcm, SND_PCM_FORMAT_U8,
                                    SND_PCM_ACCESS_RW_INTERLEAVED, 1, rate, 1,
                                    500000 ) ) >= 0 &&
         ( e = snd_pcm_get_params ( pcm, & buffer_size, & period ) ) >= 0 )
      break ;

    close () ;
    usleep ( 200000 ) ;
  }

  if ( pcm == NULL )
  {
    fprintf ( stderr, "No sound: %s\n", snd_strerror ( e ) ) ;
    return ;
  }

  error = SL_FALSE ;
}

void slDSP::close ()
{
  if ( pcm != NULL )
    snd_pcm_close ( pcm ) ;

  pcm = NULL ;
}

int slDSP::getDriverBufferSize () { return error ? 0 : chunk ; }

void slDSP::getBufferInfo () {}

void slDSP::write ( void *buffer, size_t length )
{
  if ( error || length == 0 )
    return ;

  snd_pcm_sframes_t n = snd_pcm_writei ( pcm, buffer, length ) ;

  if ( n == -EAGAIN )
    return ;

  // Sound ran dry (loading, a slow frame) or went away: start over once.
  if ( n < 0 && ( snd_pcm_recover ( pcm, n, 1 ) < 0 ||
                  snd_pcm_writei ( pcm, buffer, length ) < 0 ) )
    error = SL_TRUE ;

  // By itself it would wait for a full buffer, and the game never fills it.
  if ( ! error && snd_pcm_state ( pcm ) == SND_PCM_STATE_PREPARED )
    snd_pcm_start ( pcm ) ;
}

static float waiting ()
{
  snd_pcm_sframes_t room = snd_pcm_avail_update ( pcm ) ;

  if ( room < 0 || room > (snd_pcm_sframes_t) buffer_size )
    return 0.0f ;

  return (float) ( buffer_size - room ) ;
}

float slDSP::secondsUsed ()
{
  return error ? 0.0f : waiting () / rate ;
}

float slDSP::secondsRemaining ()
{
  return error ? 0.0f : ( buffer_size - waiting () ) / rate ;
}

void slDSP::sync () {}

void slDSP::stop ()
{
  if ( error )
    return ;

  snd_pcm_drop ( pcm ) ;
  snd_pcm_prepare ( pcm ) ;
}
