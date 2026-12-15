"""Signal metrics. Neither label accuracy nor loudness enters the main score."""
import numpy as np
from scipy.fft import rfft, irfft, rfftfreq
from scipy.signal import find_peaks
from corpus import RATE

LENS = (512,2048,8192)
CENTERS = 80*2**(np.arange(14)*.5)
BANDS = ['Hz'+str(int(round(hz))) for hz in CENTERS]
METRICS = ['mr','sc','logmag','lsd','band','harm','env','attack','decay','crest']


def db(x):
    return 20*np.log10(np.maximum(x,1e-9))


def rms(x):
    return np.sqrt(np.mean(np.square(x,dtype='d')))


def normalized(x):
    z = np.asarray(x,dtype='f')
    if z.ndim!=1 or not np.isfinite(z).all() or rms(z)<1e-7:
        raise ValueError('Invalid audio signal')
    return z/np.float32(rms(z))


def frames(x,n,step):
    return np.lib.stride_tricks.sliding_window_view(x,n)[::step]


def stft(x,n):
    h = np.hanning(n).astype('f')
    return abs(rfft(frames(x,n,n//2)*h))*np.float32(2/h.sum())


def envelope(x):
    return db(np.sqrt(np.mean(frames(x,480,480)**2,axis=1)))


def pitches(dry):
    # Autocorrelation on dry, not on either processed result. Keep stable,
    # strongly periodic frames. This is a harmonic proxy, not a polyphonic F0.
    n = 8192
    x = frames(dry,n,n//2).astype('d')
    x -= x.mean(axis=1,keepdims=True)
    energy = np.mean(x*x,axis=1)
    corr = irfft(abs(rfft(x,n*2))**2)[:,:850]
    corr /= np.maximum(corr[:,0:1],1e-15)
    corr *= n/(n-np.arange(corr.shape[1]))
    result = []
    for index,z in enumerate(corr):
        if energy[index] < np.max(energy)*.003:
            continue
        peaks = find_peaks(z,height=.76)[0]
        peaks = peaks[(peaks>55)&(peaks<800)]
        if not len(peaks):
            continue
        p = peaks[z[peaks]>.94*max(z[peaks])][0]
        lag = p+.5*(z[p+1]-z[p-1])/max(1e-9,2*z[p]-z[p-1]-z[p+1])
        centers = np.rint(np.arange(1,9)*n/lag).astype(int)
        result.append((index,centers))
    return result


def harmonics(mag,notes):
    rows = []
    for i,b in notes:
        level = np.sqrt(np.sum(mag[i,b[:,None]+np.arange(-2,3)]**2,axis=1))
        rows.append(np.maximum(-50,db(level/(np.linalg.norm(level)+1e-10))))
    return np.array(rows)


def bandpower(mag,hz):
    power = np.mean(mag**2,axis=0)
    return np.array([db(np.sqrt(power[(hz>=f/2**.25)&(hz<f*2**.25)].sum()))
                     for f in CENTERS])


class Target:
    def __init__(self,dry,ref):
        assert len(dry)==len(ref)
        self.length = len(ref)
        y = normalized(ref)
        self.notes = pitches(dry)
        self.amps = [stft(y,n) for n in LENS]
        self.ref_env = envelope(y)
        self.ref_crest = db(np.max(abs(y)))
        self.floor = self.ref_env.max()-42
        self.active = self.ref_env>self.floor
        d = envelope(normalized(dry))
        # Local peaks of a 30 ms positive level change, separated by 150 ms.
        delta = d[3:]-d[:-3]
        peaks = find_peaks(delta,height=3,distance=15)[0]+3
        self.picks = peaks[(peaks+25<len(d))&(d[peaks]>d.max()-23)]
        self.harm = harmonics(self.amps[-1],self.notes)
        hz = rfftfreq(LENS[-1],1/RATE)
        self.bands = bandpower(self.amps[-1],hz)

    def score(self,candidate):
        assert len(candidate)==self.length
        x = normalized(candidate)
        convergence,logmag,lsd = [],[],[]
        for n,ref in zip(LENS,self.amps):
            hz = rfftfreq(n,1/RATE)
            mag = stft(x,n)
            roi = (hz>=60)&(hz<=8000)
            a,b = ref[:,roi],mag[:,roi]
            # Silence floor and active-frame selection are derived from the
            # *target only*, then held fixed for every system and condition.
            energy = np.mean(a*a,axis=1)
            active = energy>energy.max()*1e-4
            a,b = a[active],b[active]
            convergence.append(rms(a-b)/rms(a))
            floor = np.max(a)*1e-3
            diff = np.log(np.maximum(floor,a))-np.log(np.maximum(floor,b))
            logmag.append(np.mean(abs(diff)))
            lsd.append(np.mean(np.sqrt(np.mean(diff**2,axis=1)))*20/np.log(10))
        score = {'mr':np.mean(convergence)+np.mean(logmag),
                 'sc':np.mean(convergence),'logmag':np.mean(logmag),'lsd':np.mean(lsd)}
        residuals = bandpower(mag,hz)-self.bands
        score['band'] = np.mean(abs(residuals))
        score['harm'] = np.mean(abs(harmonics(mag,self.notes)-self.harm)) if self.notes else np.nan
        e = np.maximum(self.floor,envelope(x))-np.maximum(self.floor,self.ref_env)
        score['env'] = rms(e[self.active])
        # Change in level over attack (30 ms) and early decay (50 to 250 ms).
        i = self.picks
        score['attack'] = np.mean(abs(e[i]-e[i-3])) if len(i) else np.nan
        score['decay'] = np.mean(abs(e[i+25]-e[i+5])) if len(i) else np.nan
        score['crest'] = abs(db(np.max(abs(x)))-self.ref_crest)
        score['picks'] = len(i)
        score['periodic'] = len(self.notes)
        score.update(zip(BANDS,residuals))
        return score
