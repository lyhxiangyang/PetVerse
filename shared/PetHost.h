// AppKit shell shared by the two macOS builds. All calls run on the main thread.
// Nonnegative action codes index the validated manifest; -1 play once, -2 quit, -3 flush.
typedef void (*PetAction)(int);
int PetInstall(void *window, PetAction action);
const char *PetOptions(void);
void PetReady(const char *rendererJSON);
void PetProof(int tile, const char *pngBase64);
void PetFinish(const char *timelineJSON);
void PetError(const char *message);
