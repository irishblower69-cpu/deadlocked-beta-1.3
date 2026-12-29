/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The library replacements every game shares (lib/), one per entry of
 * port/game/common/libraries.tsv, with the signature given there in the
 * port's types (a pointer is a gaddr). Each game's libraries.c (hostgen)
 * binds the game's addresses to them. test_hostgen.py checks that this list
 * and the table agree. */
#ifndef OPENRAC_GAME_LIB_H
#define OPENRAC_GAME_LIB_H

#include "deadrac/guest.h"

#ifdef __cplusplus
extern "C" {
#endif

/* libc */
int deadrac_lib_memcmp(gaddr, gaddr, unsigned int);
gaddr deadrac_lib_memcpy(gaddr, gaddr, unsigned int);
gaddr deadrac_lib_memset(gaddr, int, unsigned int);
gaddr deadrac_lib_memchr(gaddr, int, unsigned int);
gaddr deadrac_lib_strchr(gaddr, int);
int deadrac_lib_strcmp(gaddr, gaddr);
gaddr deadrac_lib_strcpy(gaddr, gaddr);
int deadrac_lib_strlen(gaddr);
int deadrac_lib_strncmp(gaddr, gaddr, int);
gaddr deadrac_lib_strncpy(gaddr, gaddr, int);
/* kernel */
int deadrac_lib_AddIntcHandler(int, gaddr, int);
int deadrac_lib_RemoveIntcHandler(int, int);
int deadrac_lib_AddDmacHandler(int, gaddr, int);
int deadrac_lib_RemoveDmacHandler(int, int);
int deadrac_lib_CreateThread(gaddr);
int deadrac_lib_DeleteThread(int);
int deadrac_lib_StartThread(int, gaddr);
int deadrac_lib_TerminateThread(int);
void deadrac_lib_ExitThread(void);
int deadrac_lib_ChangeThreadPriority(int, int);
int deadrac_lib_RotateThreadReadyQueue(int);
int deadrac_lib_GetThreadId(void);
int deadrac_lib_CreateSema(gaddr);
int deadrac_lib_DeleteSema(int);
int deadrac_lib_SignalSema(int);
int deadrac_lib_WaitSema(int);
int deadrac_lib_EnableCache(int);
void deadrac_lib_FlushCache(int);
void deadrac_lib_SyncDCache(gaddr, gaddr);
void deadrac_lib_InvalidDCache(gaddr, gaddr);
int deadrac_lib_sceSifDmaStat(unsigned int);
unsigned int deadrac_lib_sceSifSetDma(gaddr, int);
void deadrac_lib_SetGsCrt(int interlace, int mode, int field);
void deadrac_lib_GsPutIMR(unsigned int mask);
unsigned long long deadrac_lib_GsGetIMR(void);
int deadrac_lib_EnableIntc(int);
int deadrac_lib_DisableIntc(int);
int deadrac_lib_DisableDmac(int);
int deadrac_lib_EnableDmac(int);
void deadrac_lib_Exit(int);
int deadrac_lib_AddDmacHandler2(int, gaddr, int, gaddr);
int deadrac_lib_AddIntcHandler2(int, gaddr, int, gaddr);
int deadrac_lib_SetAlarm(unsigned short, gaddr, gaddr);
int deadrac_lib_ReferThreadStatus(int, gaddr);
int deadrac_lib_SleepThread(void);
int deadrac_lib_WakeupThread(int);
int deadrac_lib_SuspendThread(int);
gaddr deadrac_lib_EndOfHeap(void);
int deadrac_lib_PollSema(int);
void deadrac_lib_SetOsdConfigParam(gaddr);
void deadrac_lib_GetOsdConfigParam(gaddr);
void deadrac_lib_GetOsdConfigParam2(gaddr, int, int);
int deadrac_lib__SetTLBEntry(unsigned int, unsigned int, unsigned int, unsigned int, unsigned int);
int deadrac_lib_Copy(gaddr, gaddr, int);
int deadrac_lib_iCopy(gaddr, gaddr, int);
gaddr deadrac_lib_GetEntryAddress(int);
void deadrac_lib_SetSyscall(int, gaddr);
gaddr deadrac_lib_FindAddress(gaddr, gaddr, gaddr);
void deadrac_lib_sceSifStopDma(void);
void deadrac_lib_SetVSyncFlag(gaddr, gaddr);
void deadrac_lib_sceSifSetDChain(void);
int deadrac_lib_sceSifSetReg(unsigned int, int);
int deadrac_lib_sceSifGetReg(unsigned int);
int deadrac_lib_Deci2Call(int, gaddr);
int deadrac_lib_GetMemorySize(void);
int deadrac_lib__InitTLB(void);
int deadrac_lib_RFU000(void);
void deadrac_lib_ResumeT3IntrDispatch(int);
int deadrac_lib_Interrupt2Iop(int);
int deadrac_lib_ReleaseAlarm(int);
int deadrac_lib_ReleaseWaitThread(int);
int deadrac_lib_CancelWakeupThread(int);
int deadrac_lib_ResumeThread(int);
void deadrac_lib_SetGsHParam(gaddr, gaddr, gaddr, gaddr);
int deadrac_lib_SetEventFlag(int, unsigned int);
int deadrac_lib_DisableIntcHandler(int, int);
int deadrac_lib_DisableDmacHandler(int, int);
int deadrac_lib_DisableCache(int);
unsigned int deadrac_lib_GetCop0(int);
void deadrac_lib_SetCPUTimerHandler(gaddr);
void deadrac_lib_SetPgifHandler(gaddr);
void deadrac_lib__ExecOSD(int, gaddr);
/* sif */
void deadrac_lib_sceSifInitRpc(int);
int deadrac_lib_sceSifBindRpc(gaddr, unsigned int, int);
int deadrac_lib_sceSifCallRpc(gaddr, int, int, gaddr, int, gaddr, int, gaddr, gaddr);
int deadrac_lib_sceSifCheckStatRpc(gaddr);
/* fileio */
int deadrac_lib_sceFsReset(void);
int deadrac_lib_sceOpen(gaddr, int, ...);
int deadrac_lib_sceClose(int);
int deadrac_lib_sceLseek(int, int, int);
int deadrac_lib_sceRead(int, gaddr, int);
int deadrac_lib_sceWrite(int, gaddr, int);
/* sif */
int deadrac_lib_sceSifInitIopHeap(void);
int deadrac_lib_sceSifAllocIopHeap(int);
int deadrac_lib_sceSifFreeIopHeap(int);
int deadrac_lib_sceSifLoadModuleBuffer(gaddr, int, gaddr);
int deadrac_lib_sceSifSyncIop(void);
int deadrac_lib_sceSifRebootIop(gaddr);
/* kernel */
int deadrac_lib_DIntr(void);
int deadrac_lib_EIntr(void);
/* vu */
void deadrac_lib_sceGsResetPath(void);
int deadrac_lib_sceGsSyncPath(int, unsigned short);
/* libgcc */
void deadrac_lib___main(void);
double deadrac_lib___extendsfdf2(float);
long long deadrac_lib___muldi3(long long, long long);
unsigned long long deadrac_lib___udivdi3(unsigned long long, unsigned long long);
unsigned long long deadrac_lib___umoddi3(unsigned long long, unsigned long long);
long long deadrac_lib___divdi3(long long, long long);
long long deadrac_lib___moddi3(long long, long long);
unsigned long long deadrac_lib___fixunsdfdi(double);
double deadrac_lib___adddf3(double, double);
double deadrac_lib___subdf3(double, double);
double deadrac_lib___muldf3(double, double);
double deadrac_lib___divdf3(double, double);
int deadrac_lib___cmpdf2(double, double);
double deadrac_lib___floatsidf(int);
int deadrac_lib___fixdfsi(double);
unsigned int deadrac_lib___fixunsdfsi(double);
float deadrac_lib___truncdfsf2(double);
/* cdvd */
int deadrac_lib_sceCdSync(int);
int deadrac_lib_sceCdInit(int);
int deadrac_lib_sceCdDiskReady(int);
int deadrac_lib_sceCdMmode(int);
int deadrac_lib_sceCdRead(unsigned int, unsigned int, gaddr, gaddr);
/* Told of every sceCdRead (sector, count) while set: an interface run notes the sectors the game
 * read (program/interface_runs.cpp). NULL otherwise. */
extern void (*deadrac_cdvd_read_hook)(unsigned int sector, unsigned int count);
int deadrac_lib_sceCdGetError(void);
int deadrac_lib_sceCdBreak(void);
int deadrac_lib_sceCdReadClock(gaddr);
/* graph */
void deadrac_lib_sceGsResetGraph(short, short, short, short);
void deadrac_lib_sceGsSetDefDispEnv(gaddr, short, short, short, short, short);
void deadrac_lib_sceGsPutDispEnv(gaddr);
int deadrac_lib_sceGsPutDrawEnv(gaddr);
int deadrac_lib_sceGsSyncV(int);
void deadrac_lib_sceGsSetDefLoadImage(gaddr, short, short, short, short, short, short, short);
int deadrac_lib_sceGsSetDefStoreImage(gaddr, short, short, short, short, short, short, short);
int deadrac_lib_sceGsExecLoadImage(gaddr, gaddr);
int deadrac_lib_sceGsExecStoreImage(gaddr, gaddr);
// While set, sceGsExecLoadImage and sceGsExecStoreImage move nothing: a game's host C sets it around
// what parks main RAM in the GS's memory for the console's movie decoder, which the port's has no use for.
extern int deadrac_lib_gs_images_parked;

gaddr deadrac_lib_sceGsSyncVCallback(gaddr);
void deadrac_lib__GetGsDxDyOffset(int, gaddr, gaddr, gaddr, gaddr);
/* dma */
int deadrac_lib_sceDmaReset(int);
void deadrac_lib_sceDmaSend(gaddr, gaddr);
/* mc */
int deadrac_lib_sceMcInit(void);
int deadrac_lib_sceMcOpen(int, int, gaddr, int);
int deadrac_lib_sceMcMkdir(int, int, gaddr);
int deadrac_lib_sceMcClose(int);
int deadrac_lib_sceMcSeek(int, int, int);
int deadrac_lib_sceMcRead(int, gaddr, int);
int deadrac_lib_sceMcWrite(int, gaddr, int);
int deadrac_lib_sceMcSync(int, gaddr, gaddr);
int deadrac_lib_sceMcGetInfo(int, int, gaddr, gaddr, gaddr);
int deadrac_lib_sceMcGetDir(int, int, gaddr, unsigned int, int, gaddr);
int deadrac_lib_sceMcFormat(int, int);
int deadrac_lib_sceMcDelete(int, int, gaddr);
int deadrac_lib_sceMcUnformat(int, int);
int deadrac_lib_sceMcChdir(int, int, gaddr, gaddr);
/* dbc */
int deadrac_lib_sceDbcInit(void);
/* pad2 */
int deadrac_lib_scePad2Init(int);
int deadrac_lib_scePad2CreateSocket(gaddr, gaddr);
int deadrac_lib_scePad2Read(int, gaddr);
int deadrac_lib_scePad2GetButtonProfile(int, gaddr);
int deadrac_lib_scePad2GetState(int);
/* vib */
int deadrac_lib_sceVibGetProfile(int, gaddr);
int deadrac_lib_sceVibSetActParam(int, int, gaddr, int, gaddr);
/* vu0 */
void deadrac_lib_sceVu0RotMatrixZ(gaddr, gaddr, float);
void deadrac_lib_sceVu0RotMatrixX(gaddr, gaddr, float);
void deadrac_lib_sceVu0RotMatrixY(gaddr, gaddr, float);
/* scf */
int deadrac_lib_sceScfGetLanguage(void);
void deadrac_lib_sceScfGetLocalTimefromRTC(gaddr);
/* 989snd */
int deadrac_lib_snd_StartSoundSystem(void);
int deadrac_lib_snd_FlushSoundCommands(void);
unsigned int deadrac_lib_snd_BankLoadByLoc(int, int);
void deadrac_lib_snd_BankLoadFromEE_CB(int, int, long long);
void deadrac_lib_snd_ResolveBankXREFS(void);
void deadrac_lib_snd_UnloadBank(int);
void deadrac_lib_snd_SetMasterVolume(int, int);
void deadrac_lib_snd_SetPlaybackMode(int);
void deadrac_lib_snd_StopAllSounds(void);
void deadrac_lib_snd_StopSound(int);
void deadrac_lib_snd_PauseAllSoundsInGroup(int);
void deadrac_lib_snd_ContinueAllSoundsInGroup(int);
void deadrac_lib_snd_StopAllSoundsInGroup(int);
void deadrac_lib_snd_SoundIsStillPlaying_CB(int, int, int);
void deadrac_lib_snd_reset_state_and_flush_commands(void);
int deadrac_lib_snd_InitVAGStreamingEx(int, int, int, int);
void deadrac_lib_snd_StopAllStreams(void);
void deadrac_lib_snd_PlayVAGStreamByLocEx_CB(
    int, int, int, int, int, int, int, int, int, int, long long
);
void deadrac_lib_snd_PlayVAGStreamStereo_CB(int, int, int, int, int, int, int, long long);
void deadrac_lib_snd_PauseVAGStream(int);
void deadrac_lib_snd_ContinueVAGStream(int);
void deadrac_lib_snd_GetVAGStreamTimeRemaining_CB(int, int, int);
void deadrac_lib_snd_IsVAGStreamBuffered_CB(int, int, int);
void deadrac_lib_snd_StreamSafeCheckCDIdle(int);
int deadrac_lib_snd_StreamSafeCdRead(int, int, int);
int deadrac_lib_snd_StreamSafeCdSync(int);
int deadrac_lib_snd_StreamSafeCdBreak(void);
int deadrac_lib_snd_StreamSafeCdGetError(void);
int deadrac_lib_snd_StreamSafeCdCallback(int);
void deadrac_lib_snd_PreAllocReverbWorkArea(int, int);
void deadrac_lib_snd_AutoReverb(int, int, int, int);
void deadrac_lib_snd_ResetMovieSound(void);
void deadrac_lib_snd_StartMovieSound(int, int, int, int, int);
int deadrac_lib_snd_UpdateMovieADPCM(int, int);
int deadrac_lib_snd_GetMovieNAX(void);
int deadrac_lib_snd_GetDopplerPitchMod(int);

/* Going Commando's and Up Your Arsenal's 989snd (lib/snd.c): requests whose answers go to a
 * callback at a later snd_Pump, as their library hands them on. */
int deadrac_lib_snd_Pump(void);
int deadrac_lib_snd_PlaySoundVolPanPMPB_CB(int, int, int, int, int, int, int, long long);
int deadrac_lib_snd_SetSoundParams_CB(int, int, int, int, int, int, int, long long);
int deadrac_lib_snd_PlayVAGStreamTwoParts_CB(
    int, int, int, int, int, int, int, int, int, int, int, long long
);
int deadrac_lib_snd_BankLoadFromIOP(int);

/* Host entry points for each game's host C, not library functions:
 * - request: a request the library takes: `answer_of(args)` (NULL: nothing for the engine to do,
 *   answered 0) is run when the requests taken are sent, and its answer goes to `callback(answer,
 *   argument)` at the pump after; `count` words of `args` are copied. A request of no words and no
 *   callback, with nothing taken or out, is answered at once, as the library sends it.
 * - request_sync: as snd_SendCommandSync: the callbacks out run first, then `answer_of(args)`,
 *   whose answer is returned (NULL: 0).
 * - client_reset: LoadExecPS2 ended the program: its requests dropped (their callbacks are its
 *   code) and every sound stopped, as the console's IOP is reset for the next executable. */
#define OPENRAC_SND_REQUEST_ARGS 8
typedef int (*OpenracSndAnswer)(const int32_t* args);
void deadrac_snd_request(
    OpenracSndAnswer answer_of, const int32_t* args, int count, gaddr callback, long long argument
);
int deadrac_snd_request_sync(OpenracSndAnswer answer_of, const int32_t* args);
void deadrac_snd_client_reset(void);

/* The IOP's memory from an address on, as sceSifSetDma left it, and how many bytes follow; NULL
 * past its end. A host accessor, not a library function. */
const uint8_t* deadrac_iop_bytes(uint32_t address, size_t* available);

#ifdef __cplusplus
}
#endif

#endif /* OPENRAC_GAME_LIB_H */
