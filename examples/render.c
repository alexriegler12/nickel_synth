/* Host example. Only this application allocates the input file. */
#include "nickel.h"
#include <stdio.h>
#include <stdlib.h>
static Nickel synth;
static nickel_i16 pcm[256];
int main(int argc, char **argv)
{
    FILE *f;
    unsigned char *data, b[2];
    long size, n, i;
    unsigned long total = 0;
    unsigned int voices;
    nickel_u16 x;
    NickelPart part;
    if (argc != 2 && argc != 3 && argc != 6) return 2;
    voices = argc >= 3 ? (unsigned int)atoi(argv[2]) : NICKEL_VOICES;
    f = fopen(argv[1], "rb");
    if (!f) return 3;
    if (fseek(f,0,SEEK_END) || (size = ftell(f)) <= 0 || fseek(f,0,SEEK_SET)) { fclose(f); return 3; }
    data = (unsigned char *)malloc((size_t)size);
    if (!data || fread(data,1,(size_t)size,f) != (size_t)size) { fclose(f); free(data); return 3; }
    fclose(f);
    if (!nickel_midi_open_memory(&synth,data,(unsigned long)size,voices)) { free(data); return 4; }
    if (argc == 6) {
        part.instrument = (unsigned char)atoi(argv[3]); part.volume = (nickel_u16)atoi(argv[4]); part.transpose = (signed char)atoi(argv[5]);
        if (!nickel_set_part(&synth,0,&part)) { free(data); return 4; }
    }
    while ((n = nickel_render(&synth,pcm,256U)) > 0) {
        for (i=0;i<n;++i) {
            x=(nickel_u16)pcm[i]; b[0]=(unsigned char)x; b[1]=(unsigned char)(x>>8);
            if (fwrite(b,1,2,stdout)!=2) { free(data); return 5; }
        }
        total += (unsigned long)n;
        if (total > NICKEL_OUTPUT_RATE * 600UL) { free(data); return 6; }
    }
    fprintf(stderr,"%lu words at %lu Hz, state %lu bytes\n",total,NICKEL_OUTPUT_RATE,(unsigned long)sizeof(synth));
    free(data); return n < 0 ? 7 : 0;
}
