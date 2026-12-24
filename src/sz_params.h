// Written by tools/panel.py: do not edit. The order and the ids are permanent.
#pragma once
#include "mpc_plugin.h"
namespace sz {
enum Param { kvolume, kcard, kpitch, krate, kdepth, kesend, ketime, kefb, kbig, ktone, kcolour, kglide, ksag, ko2level, ko2int, ko2det, kdrift, knoise, kndecay, kntone, ktoystep, kcutoff, kreso, kdrive, kspeaker, kshape, kdirect, klsync, kspeed, kcharge, kdisch, kdwave, kdto, kdrate, kdamt, kfirst, krestart, kattack, kpdepth, kshot, kstime, kscurve, krepeat, kdecay, krfilter, krpitch, kvelocity, kesync, kelow, kehigh, kwow, kflutter, khead2, kping, kereturn, kesat, kthrowlv, khowlpush, keglide, kspring, ksdecay, kstone, kkickl, kwidth, kkeys, ktrig, kvoices, kbend, kwheel, kafter, ktrans, ktune, kb_siren, kb_shot, kb_throw, kb_cut, kb_howl, kb_kick, kpadx, kpady, klcone, klbeacon, Count };
constexpr int kSound = kb_siren, kConeSteps = 8, kBeaconSteps = 16, kCards = 32;
inline mpc::Param descriptor(int i) {
    switch (i) {
    case 0: return mpc::floatParam("volume","Volume",-40,6,-6,"",1);
    case 1: return mpc::choiceParam("card","Siren",{"Classic Wail","Fast Whoop","Fall Chirp","Hi-Lo","Patrol Wail","Patrol Yelp","Two Tone","Engine Bell","Air Raid","Sine Wobble","Deep Dive","Test Beeps","Morse Tap","Bubble","Laser","Ray Zap","Machine Gun","Bomb Drop","Saucer","Ring Scream","Bird Call","Alarm Buzz","Riser","Foghorn","Yard Whistle","Double Whoop","Sonar Ping","Power Down","Tape Spin","Thunder","Toy Patrol","Low Horn"},0);
    case 2: return mpc::intParam("pitch","Pitch",-24,24,0,"");
    case 3: return mpc::floatParam("rate","Rate",-100,100,0,"",0);
    case 4: return mpc::floatParam("depth","Depth",0,200,100,"",0);
    case 5: return mpc::floatParam("esend","Echo Send",0,100,35,"",0);
    case 6: return mpc::floatParam("etime","Echo Time",0,100,62.5,"",0);
    case 7: return mpc::floatParam("efb","Feedback",0,110,55,"",0);
    case 8: return mpc::choiceParam("big","Big Knob",{"Off","70 Hz","110 Hz","170 Hz","260 Hz","410 Hz","650 Hz","1 kHz","1.6 kHz","2.5 kHz","4 kHz","7.5 kHz"},0);
    case 9: return mpc::choiceParam("tone","Tone",{"As Card","555 Pulse","Square","Round","Triangle","Toy Chip","Ring"},0);
    case 10: return mpc::floatParam("colour","Colour",-100,100,0,"",0);
    case 11: return mpc::floatParam("glide","Glide",0,100,0,"",0);
    case 12: return mpc::floatParam("sag","Battery",-100,100,0,"",0);
    case 13: return mpc::floatParam("o2level","Osc 2",0,100,0,"",0);
    case 14: return mpc::intParam("o2int","Interval",-24,24,7,"");
    case 15: return mpc::floatParam("o2det","Detune",-50,50,7,"",0);
    case 16: return mpc::floatParam("drift","Jitter",0,100,20,"",0);
    case 17: return mpc::floatParam("noise","Noise",0,100,0,"",0);
    case 18: return mpc::floatParam("ndecay","Noise Decay",0,100,50,"",0);
    case 19: return mpc::floatParam("ntone","Noise Tone",0,100,55,"",0);
    case 20: return mpc::floatParam("toystep","Toy Step",0.5,6,2,"",1);
    case 21: return mpc::floatParam("cutoff","Cutoff",0,100,90,"",0);
    case 22: return mpc::floatParam("reso","Resonance",0,100,15,"",0);
    case 23: return mpc::floatParam("drive","Drive",0,100,20,"",0);
    case 24: return mpc::choiceParam("speaker","Speaker",{"Direct","Horn","Scoop Bin","Transistor","Megaphone"},0);
    case 25: return mpc::choiceParam("shape","Shape",{"As Card","Hi-Lo","Smooth","Wail","Up","Down","Triangle","Sine","Burst","Toy Steps","Off"},0);
    case 26: return mpc::choiceParam("direct","Direction",{"Normal","Flipped"},0);
    case 27: return mpc::choiceParam("lsync","Sweep Sync",{"Free","4 Bars","2 Bars","1 Bar","1/2","1/4","1/4 T","1/8","1/8 T","1/16","1/32"},0);
    case 28: return mpc::choiceParam("speed","Speed",{"Slow","Mid","Fast"},1);
    case 29: return mpc::floatParam("charge","Charge",-100,100,0,"",0);
    case 30: return mpc::floatParam("disch","Discharge",-100,100,0,"",0);
    case 31: return mpc::choiceParam("dwave","Drift Wave",{"Off","Sine","Triangle","Random"},0);
    case 32: return mpc::choiceParam("dto","Drift To",{"Rate","Depth","Pitch"},2);
    case 33: return mpc::logParam("drate","Drift Rate",0.02,8,0.2,"",2);
    case 34: return mpc::floatParam("damt","Drift Amount",0,100,25,"",0);
    case 35: return mpc::floatParam("first","First Sweep",0,100,50,"",0);
    case 36: return mpc::choiceParam("restart","Restart",{"Off","On"},1);
    case 37: return mpc::floatParam("attack","Attack",0,100,2,"",0);
    case 38: return mpc::floatParam("pdepth","Pad Range",0,36,24,"",0);
    case 39: return mpc::intParam("shot","Shot Amount",-48,48,0,"");
    case 40: return mpc::floatParam("stime","Shot Time",-100,100,0,"",0);
    case 41: return mpc::floatParam("scurve","Shot Curve",-100,100,0,"",0);
    case 42: return mpc::floatParam("repeat","Repeat",0,100,0,"",0);
    case 43: return mpc::floatParam("decay","Decay",-100,100,0,"",0);
    case 44: return mpc::floatParam("rfilter","Filter Sweep",-100,100,0,"",0);
    case 45: return mpc::intParam("rpitch","Pitch Sweep",-48,48,0,"");
    case 46: return mpc::floatParam("velocity","Velocity",0,100,50,"",0);
    case 47: return mpc::choiceParam("esync","Time Mode",{"Free","Synced"},1);
    case 48: return mpc::logParam("elow","Low Cut",30,1500,200,"",0);
    case 49: return mpc::logParam("ehigh","High Cut",800,12000,3200,"",0);
    case 50: return mpc::floatParam("wow","Wow",0,100,30,"",0);
    case 51: return mpc::floatParam("flutter","Flutter",0,100,30,"",0);
    case 52: return mpc::floatParam("head2","Second Head",0,100,0,"",0);
    case 53: return mpc::floatParam("ping","Ping Width",0,100,45,"",0);
    case 54: return mpc::floatParam("ereturn","Echo Level",0,100,80,"",0);
    case 55: return mpc::floatParam("esat","Tape Drive",0,100,40,"",0);
    case 56: return mpc::floatParam("throwlv","Throw Level",0,100,100,"",0);
    case 57: return mpc::floatParam("howlpush","Howl Push",0,100,40,"",0);
    case 58: return mpc::floatParam("eglide","Time Glide",0,100,45,"",0);
    case 59: return mpc::floatParam("spring","Spring",0,100,22,"",0);
    case 60: return mpc::floatParam("sdecay","Spring Decay",1.0,4.0,2.2,"",1);
    case 61: return mpc::floatParam("stone","Spring Tone",0,100,55,"",0);
    case 62: return mpc::floatParam("kickl","Kick Level",0,100,60,"",0);
    case 63: return mpc::floatParam("width","Width",0,150,100,"",0);
    case 64: return mpc::choiceParam("keys","Keys",{"Pitch","Sirens"},0);
    case 65: return mpc::choiceParam("trig","Trigger",{"Hold","Latch"},0);
    case 66: return mpc::choiceParam("voices","Voices",{"Mono","Stack 4"},0);
    case 67: return mpc::intParam("bend","Bend",0,24,12,"");
    case 68: return mpc::choiceParam("wheel","Mod Wheel",{"Rate","Depth","Pitch","Echo Send","Feedback","Big Knob","Off"},0);
    case 69: return mpc::choiceParam("after","Aftertouch",{"Throw","Rate","Depth","Howl","Off"},0);
    case 70: return mpc::intParam("trans","Transpose",-24,24,0,"");
    case 71: return mpc::floatParam("tune","Fine Tune",-100,100,0,"",0);
    case 72: return mpc::choiceParam("b_siren","Siren Key",{"Off","On"},0);
    case 73: return mpc::choiceParam("b_shot","Shot Key",{"Off","On"},0);
    case 74: return mpc::choiceParam("b_throw","Throw Key",{"Off","On"},0);
    case 75: return mpc::choiceParam("b_cut","Cut Key",{"Off","On"},0);
    case 76: return mpc::choiceParam("b_howl","Howl Key",{"Off","On"},0);
    case 77: return mpc::choiceParam("b_kick","Kick Key",{"Off","On"},0);
    case 78: return mpc::floatParam("padx","Pad Pitch",0,1,0.5,"",4);
    case 79: return mpc::floatParam("pady","Pad Rate",0,1,0,"",4);
    case 80: return mpc::floatParam("lcone","Cone",0,1,0,"",0);
    case 81: return mpc::floatParam("lbeacon","Beacon",0,1,0,"",0);
    default: return {};
    }
}
constexpr const char* unitOf[] = {"dB","","st","","%","%","%","%","","","","%","","%","st","ct","%","%","%","%","st","%","%","%","","","","","","","","","","Hz","%","%","","","st","st","","","%","","","st","%","","Hz","Hz","%","%","%","%","%","%","%","%","%","%","s","%","%","%","","","","st","","","st","ct","","","","","","","","","",""};
}
