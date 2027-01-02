// The music, one line for each instrument. How to read it: sound.h.
#pragma once
#define SONG(name, ...) static const char *const name[] = {__VA_ARGS__, 0}
// the start: clouds in the morning, in D
SONG(dawn,
     "@3v10w5o5l8$r1r1r1r1[f+4.ed4a4|f+2.e4|d4.ed4<b4|>e2.r4|f+4.ga4>d4<|b2a4f+4|g4.f+e4d4|e2c+2]2"
     "g4.ab4>d4<|a4.f+e4f+4|f+4.ab4>d4<|f+2.r4|g4.ab4>d4|c+4.<ae4a4|f+1|e1",
     "@2v8w4o3l8$[da>def+ed<a|<b>f+b>c+d<bf+d|<g>dgab>d<bg|<a>ea>dc+<aec+]5<g>dgab>d<bg|<a>ea>c+ec+<ae|<b>f+b>c+d<bf+d|<b>f+b>c+d<bf+d|<g>dgab>d<bg|<a>ea>c+ec+<ae|d<a>df+a>d<af+|<a>ea>c+ec+<ae",
     "@4v7l1$r1r1r1r1o3[(f+a>d)(f+b>d)(gb>d)(a>c+e)]4(gb>d)(a>c+e)(b>df+)(b>df+)(gb>d)(a>c+e)(a>df+)(a>c+e)",
     "@0v9o2l8$r1r1r1r1[d4.dr4a4|<b4.br4>f+4|<g4.gr4>d4|<a4.ar4>e4]4<g4.gr4>d4|<a4.ar4>e4|<b4.br4>f+4|<b4.br4>f+4|<g4.gr4>d4|<a4.ar4>e4|d4.dr4a4|<a4.ar4>e4",
     "l16v8%$................................................................[K.h.h.h.S.h.h.hkh.K.h.h.S.h.h.h.]12");
// green hills, in G
SONG(meadow,
     "@5v13w3o5l8$[d4<bgra b>d<|a4.f+rdef+|g4f+erga b|a2r b>c<b|>e4dcredc<|b4.grbag|a4b>cr<ab>c|d2rdef+|]2"
     "g4.eg4ag|f+4.df+4gf+|f+ed<b>d4ed|<b2rb>de|g4.egabg|a4.f+ab>c<a|b2.gd|<g2r2>",
     "@2v8w2o3l8$[r(b>dg)r(b>dg)(b>dg)4r(b>dg)|r(a>df+)r(a>df+)(a>df+)4r(a>df+)|r(b>eg)r(b>eg)(b>eg)4r(b>eg)|r(a>df+)r(a>df+)(a>df+)4r(a>df+)"
     "|r(g>ce)r(g>ce)(g>ce)4r(g>ce)|r(gb>d)r(gb>d)(gb>d)4r(gb>d)|r(g>ce)r(g>ce)(g>ce)4r(g>ce)|r(f+a>c)r(f+a>c)(f+a>c)4r(f+a>c)]2"
     "@4v8l1(g>ce)(a>df+)(b>df+)(b>eg)(g>ce)(a>df+)(gb>d)(gb>d)@2v8l8",
     "@0v10o2l8q6$[g.g16>g<grg>d<b|f+.f+16>f+<f+rf+a>d<|e.e16>e<ereb>d<|d.d16>d<drdaf+|c.c16>c<crcga|<b.b16>b<brb>dg|a.a16>a<ara>eg<|d.d16>d<drdf+a]2"
     "c.c16>c<crcga|d.d16>d<drdaf+|<b.b16>b<brb>f+a|e.e16>e<ereb>d<|c.c16>c<crcga|d.d16>d<drdaf+|g.g16>g<grg>d<b|g.g16>d<brgab",
     "@1v9w4p2o4l16$r1r1r1r1r1r1r1r1[gb>dgd<b]2gb>d<b|[a>df+af+d<]2a>df+d<|[gb>ege<b]2gb>e<b|[a>df+af+d<]2a>df+d<|[g>cegec<]2g>cec<|[gb>dgd<b]2gb>d<b|[a>cegec<]2a>cec<|[f+a>cdc<a]2f+a>c<a|r1r1r1r1r1r1r1r1",
     "l16v11%$[[K.h.S.hk.kh.S.h.]7K.h.S.hk.kh.S.SS]3");
// a canyon in the evening, in E
SONG(canyon,
     "@1v13w3o4l8$[e4fg+a4g+f|g+4.fe2|f4g+a>c4<ba|b2.r4|>e4dc<b4ag+|b4.ag+2|a4g+fag+fe|f4d4e2]2"
     "@6v14>e4.c<a4>c4|d4.<bg4b4|>c4.<af4a4|g+4abe2|>e4.fedc<b|>d4.edc<ba|>c4.dc<bag+|b2>e2<@1v13",
     "@2v7w1o3l8$[[(eg+b)4r(eg+b)(eg+b)r(eg+b)(eg+b)]2(fa>c)4r(fa>c)(fa>c)r(fa>c)(fa>c)|[(eg+b)4r(eg+b)(eg+b)r(eg+b)(eg+b)]3(fa>c)4r(fa>c)(fa>c)r(fa>c)(fa>c)|(fa>d)4r(fa>d)(eg+b)r(eg+b)(eg+b)]2"
     "[(a>ce)4r(a>ce)(a>ce)r(a>ce)(a>ce)|(gb>d)4r(gb>d)(gb>d)r(gb>d)(gb>d)|(fa>c)4r(fa>c)(fa>c)r(fa>c)(fa>c)|(eg+b)4r(eg+b)(eg+b)r(eg+b)(eg+b)]2",
     "@0v10o2l16q6$[[e8ee]8[f8ff]4[e8ee]12[f8ff]4[d8dd]2[e8ee]2]2[<[a8aa]4[g8gg]4>[f8ff]4[e8ee]4]2",
     "@4v7l1o3$[(eb)(eb)(fa)(eb)(eb)(eb)(fa)(fa)2(eb)2]2[(a>ce)(gb>d)(fa>c)(eg+b)]2",
     "l16v11%$[[K.hkS.hhK.hkS.hh]7K.hkS.ttKtttStSS]3");
// snow and northern lights, in E
SONG(frost,
     "@7v7w6o5l8$r1r1r1r1[g+2f+4e4|b2.g+4|a4.g+f+4e4|f+1|g+2b4>e4|d+2.c+4<|b4.ag+4f+4|e4f+2.]2"
     "a4.>c+e2<|g+4.b>d+2<|>c+4<b4a4g+4|f+2b2|>c+4.ef+2|d+4.<b>d+2<|>c+4<a4b4>c+4<|b1",
     "@3v6w5o4l16$[[eg+b>eg+e<bg+]2[c+eg+b>e<bg+e]2[<a>c+eg+ag+ec+]2[<b>d+f+b>d+<bf+d+]2]5"
     "[<a>c+ef+af+ec+]2[<b>d+f+g+bg+f+d+]2[<a>c+eg+ag+ec+]2[<b>d+f+b>d+<bf+d+]2[<a>c+ef+af+ec+]2[<b>d+f+g+bg+f+d+]2[<a>c+eg+ag+ec+]2[<b>d+f+b>d+<bf+d+]2",
     "@4v8l1o3$[(g+b>e)(g+>c+e)(a>c+e)(f+b>d+)]5(a>c+e)(b>d+f+)(a>c+e)(b>d+f+)(a>c+e)(b>d+f+)(a>c+e)(b>d+f+)",
     "@0v10o2l8$[e4.er4b>e<|c+4.c+r4g+>c+<|<a4.ar4>ea|<b4.br4>f+b]5[f+4.f+r4>c+<f+|g+4.g+r4>d+<g+|<a4.ar4>ea|<b4.br4>f+b]2",
     "l16v11%$[K.h.h.h.S.h.h.hk]4[K.h.h.h.S.h.h.hkh.K.h.h.S.h.h.h.]4[K.h.S.h.k.K.S.hk]16");
// a city at night, in A minor
SONG(neon,
     "@5v13w4o4l8$[a4.ga>c4.<|b4.ab>d4.|e4.dec4.<|b2.r4|a4.ga>c4d<|>d4.ed<b4g|a2>c4e4|g2e2<]2"
     ">f4edf4a4|e4dce4a4|f4ec<a4>c4|d2g2|f4edf4>c4<|e4cea4e4|f4.ed4c4|d2<b2",
     "@6v10w1o3l8q4$[r(a>cf)4(a>cf)r(a>cf)4(a>cf)|r(b>dg)4(b>dg)r(b>dg)4(b>dg)|r(>cea)4(>cea)r(>cea)4(>cea)|r(b>eg)4(b>eg)r(b>eg)4(b>eg)|r(a>cf)4(a>cf)r(a>cf)4(a>cf)|r(b>dg)4(b>dg)r(b>dg)4(b>dg)|r(>cea)4(>cea)r(>cea)4(>cea)|r(>ceg)4(>ceg)r(>ceg)4(>ceg)]2"
     "[r(a>df)4(a>df)r(a>df)4(a>df)|r(a>ce)4(a>ce)r(a>ce)4(a>ce)|r(a>cf)4(a>cf)r(a>cf)4(a>cf)|r(b>dg)4(b>dg)r(b>dg)4(b>dg)]2",
     "@0v9o2l16q6$[[ff>f<f]4[gg>g<g]4<[aa>a<a]4>[ee>e<e]4[ff>f<f]4[gg>g<g]4<[aa>a<a]4>[cc>c<c]4]2[[dd>d<d]4<[aa>a<a]4>[ff>f<f]4[gg>g<g]4]2",
     "@1v7w6o5l16$r1r1r1r1r1r1r1r1[fc<a>c]4[gd<b>d]4[aece]4[ge<b>e]4[fc<a>c]4[gd<b>d]4[aece]4[gece]4[[fd<a>d]4[ec<a>c]4[fc<a>c]4[gd<b>d]4]2",
     "@4v7l1o4$[(fa)(gb)(a>c)(gb)(fa)(gb)(a>c)(g>c)]2[(fa)(ea)(f>c)(g>d)]2",
     "l16v11%$[[K.h.S.h.K.hkS.h.]7K.h.S.hkKkhkSSSS]3");
// under the sea, in E flat
SONG(reef,
     "@1v10w4o5l8$[g4b->d4<b-g4|e-4gb-4ge-4|a-4.gfe-f4|d2.r4|g4b->d4e-f4|e-4d<b-4gb-4|a-4gfg4a-4|b-2.r4]2"
     "@7v9>c4.<b->c4e-4|d4.<b-g4b-4|a-4.b->c4<a-4|b-2f2|>c4.de-4c4|d4.e-d4<b-4|>c4<b-4a-4f4|e-2.r4@1v10",
     "@2v8w2o3l8$[[(gb->d)4.(gb->d)r(gb->d)r4|(gb->e-)4.(gb->e-)r(gb->e-)r4|(a->ce-)4.(a->ce-)r(a->ce-)r4|(a-b->d)4.(a-b->d)r(a-b->d)r4]2]2"
     "(g>ce-)4.(g>ce-)r(g>ce-)r4|(fb->d)4.(fb->d)r(fb->d)r4|(a->ce-)4.(a->ce-)r(a->ce-)r4|(a-b->d)4.(a-b->d)r(a-b->d)r4|(g>ce-)4.(g>ce-)r(g>ce-)r4|(fb->d)4.(fb->d)r(fb->d)r4|(gb->e-)4.(gb->e-)r(a-b->d)r4|(gb->e-)4.(gb->e-)r(gb->e-)r4",
     "@0v10o2l8$[[e-4r<b->e-4<b-4>|c4rgc4g4|f4rcf4c4|<b-4r>f<b-4>f4]2]2<a-4r>e-<a-4>e-4|<g4r>d<g4>d4|f4rcf4c4|<b-4r>f<b-4>f4|<a-4r>e-<a-4>e-4|<g4r>d<g4>d4|c4rg<b-4>f4|e-4r<b->e-2",
     "@4v7l1o4$r1r1r1r1r1r1r1r1[(gb-)(gb-)(a->c)(a->d)]2(g>c)(f>d)(a->c)(a->d)(g>c)(f>d)(g>c)2(fb-)2(gb-)",
     "l16v12%$[K.h.h.K.K.h.h.K.]", "l16v11%$[x.....x.....x.......x.....x.....]");
// fire, in D minor
SONG(forge,
     "@6v14w2o4l8$[d4.dr4fe|d4.<a>r4cd|f4.dr4b-a|g4.er4fg|a4.dr4>cd<|a4.fd4f4|g4b-ag4f4|e4.de4c+4]2"
     "@5v14w4>d4.fb-4a4|g4.e>c4<b-4|a2f4d4|a4.gf4e4|f4.df4b-4|>c4.<b-g4e4|a2>c+2|e2<a2<@6v14w2",
     "@0v10o2l8q6$[[dd>d<dfdgf|dd>d<dfd>c<a]1<[b-b->b-<b-]2>[cc>c<c]2dd>d<dfdgf|dd>d<dfd>c<a|<[gg>g<g]2aa>a<aa>c+ea]2[<[b-b->b-<b-]2>[cc>c<c]2dd>d<dfdgf|dd>d<dfd>c<a]1<[b-b->b-<b-]2>[cc>c<c]2<[aa>a<a]2[aa>a<a]2>",
     "@6v10o3l8q5$[[(da>d)4.(da>d)r4(da>d)4]2(fb-)4.(fb-)r4(fb-)4|(g>c)4.(g>c)r4(g>c)4|[(da>d)4.(da>d)r4(da>d)4]2(gb->d)4.(gb->d)r4(gb->d)4|(ea)4.(ea)r4(ea)4]2"
     "(fb->d)4.(fb->d)r4(fb->d)4|(g>ce)4.(g>ce)r4(g>ce)4|[(fa>d)4.(fa>d)r4(fa>d)4]2(fb->d)4.(fb->d)r4(fb->d)4|(g>ce)4.(g>ce)r4(g>ce)4|[(ea>c+)4.(ea>c+)r4(ea>c+)4]2",
     "@4v7l1o4$r1r1r1r1r1r1r1r1(df)(df)(d)(e)(df)(df)(d)(e)(f)(g)(a)(a)(f)(g)(e)(e)",
     "l16v11%$[[K.h.S.hk.kK.S.h.]7K.kkS.kkS.S.SSSS]3");
// a road between the stars, in D
SONG(star,
     "@5v13w5o4l8$[b2>d2|c+4.<ae2|a4.gf+4a4|b2.r4|b4.>c+d4e4|f+4.ec+4<a4|>d2<a2|f+2a4>c4<]2"
     ">d4.<b>d4g4|e4.c+e4a4|f+2.e4|d2<b2>|d4.<b>d4g4|a4.ge4c+4|d1|r1<",
     "@1v7w4o4l16$[[gb>f+d<]4[a>c+ec+<]4[f+a>ec+<]4[f+b>d<b]4[gb>f+d<]4[a>c+ec+<]4[f+a>d<a]4[f+a>c<a]4]2[gb>d<b]4[a>c+ec+<]4[f+b>d<b]8[gb>d<b]4[a>c+ec+<]4[f+a>d<a]4[a>df+d<]4",
     "@4v8l1o3$[(b>df+)(a>c+e)(a>c+e)(b>df+)(b>df+)(a>c+e)(a>df+)(a>cf+)]2(b>dg)(a>c+e)(b>df+)(b>df+)(b>dg)(a>c+e)(a>df+)(a>df+)",
     "@0v9o2l8q6$[[g>g<]4<[a>a<]4>[f+>f+<]4<[b>b<]4>[g>g<]4<[a>a<]4>[d>d<]4[f+>f+<]4]2[g>g<]4<[a>a<]4[b>b<]8>[g>g<]4<[a>a<]4>[d>d<]8",
     "l16v11%$[[K.h.S.h.K.K.S.h.]7K.h.S.hkK.k.SSSS]3");
// clockwork, in F
SONG(clock,
     "@7v8w2o4l12$[a6b->c6<af4a4|f+4a6>c<a6gf+4|g6ab-6gd4g4|e2.r4|a6b->c6<a>f4e-4|d4<b-4b4>d4|c4<a4g6ab-6g|f2.r4]2"
     "b-4>d6<b-f4b-4|d6fb-6ab-2|a4>c6<af4a4|c6fa6ga2|b4>d6<bg4b4|>d4<b4g4b4|>c4<b-6ag4e4|c4d6d+e6gb-4",
     "@2v8o3l12$[[r6(a>cf)]4[r6(f+a>c)]4[r6(b->dg)]4[r6(b->ce)]4[r6(a>cf)]2[r6(a>ce-)]2[r6(b->df)]2[r6(b>df)]2[r6(a>cf)]2[r6(b->ce)]2[r6(a>cf)]4]2"
     "[r6(b->df)]8[r6(a>cf)]8[r6(b>df)]8[r6(b->ce)]8",
     "@0v10o2l4q6$[fa>c<a|df+af+|gb->d<b-|cegb-|fa>ce-|d<b-b>d|c<agc|fcfr]2b->dfd<|b-fb->d<|fa>c<a|fcfa|gb>d<b|gdgb|cege|cgeg",
     "l12v11%$[[K.hS.hK.hS.h]7K.hS.hKttStt]3");
// the finish, and how it went: in C
SONG(result,
     "@6v11w3o4l12ggg>c4.<g8>c8e8g2.r4@3v10w5l8$[e4.dc4<g4|>e4.gf4d4|c4.de4a4|g2d2]2",
     "@6v9w3o4l12eeeg4.e8g8>c8e2.r4<@2v7w3l8$[c<g>cegec<g>|d<g>dgbgd<g|a>ea>c<aecd|<g>dgbgd<b>c]2",
     "@0v10o2l4cr8c8ccg2.r4l8$[c4.cr4g4|<g4.gr4>d4|<a4.ar4>e4|<g4.gr4>d4]2",
     "@4v8o3l1(g>ce)(g>ce)$[(g>ce)(gb>d)(a>ce)(gb>d)]2",
     "l16v9%C.....k.k.k.....C...........ttSS$[K.h.S.h.k.K.S.h.]8");
static const Song songs[] = {{96, 72, dawn}, {148, 36, meadow}, {144, 36, canyon}, {128, 36, frost}, {128, 36, neon}, {126, 36, reef}, {160, 36, forge}, {166, 36, star}, {140, 32, clock}, {120, 36, result}};
enum { Dawn, Meadow, Canyon, Frosty, Neon, Reef, Forge, Star, Clockwork, Result };
