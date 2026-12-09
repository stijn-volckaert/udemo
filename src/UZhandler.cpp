/*=============================================================================
	UZHandler.cpp: Implementation of the demo manager file saver/decompressor

	Revision history:
		* Created by UsAaR33		
		* Anth: Total rewrite for better cross-platform and compiler support (06/2009)
=============================================================================*/

/*-----------------------------------------------------------------------------
	Includes/Definitions
-----------------------------------------------------------------------------*/
#include "udemoprivate.h"
#if UNREAL_TOURNAMENT_UTPG
#include "FCodec.h"
#endif
IMPLEMENT_CLASS(UUZHandler);

#define UDEMO_TMP_FILE TEXT("udemo.tmp")
#define UDEMO_UZ_TMP_FILE TEXT("udemouz.tmp")

/*-----------------------------------------------------------------------------
	execAppend - The files are downloaded using a uscript TcpLink class. Every
	file is received in chunks of 255 bytes. The 255 byte arrays are then pushed
	to this function and appended to a buffer
-----------------------------------------------------------------------------*/
void UUZHandler::execAppend (FFrame& Stack, RESULT_DECL)
{ 
	guard (UUZHandler::execAppend);
	P_GET_BYTE(Count);
	P_GET_ARRAY_REF(BYTE,B); //get byte array
	P_FINISH;		
	// Create FileWriter if needed
	if (!UzAr)
	{
		// A download that timed out or was cancelled keeps its writer until it is
		// garbage collected, and the writer holds the file exclusively. Only one
		// download runs at a time, so any other open writer is an abandoned one.
		for (TObjectIterator<UUZHandler> It; It; ++It)
		{
			if (*It != this && It->UzAr)
			{
				delete (FArchive*)It->UzAr;
				It->UzAr = NULL;
			}
		}
		GLog->Logf(TEXT("Creating temporary file: ") UDEMO_UZ_TMP_FILE);
		UzAr = GFileManager->CreateFileWriter(UDEMO_UZ_TMP_FILE, FILEWRITE_NoFail, GError);
	}	
	// Append
	((FArchive*)UzAr)->Serialize(B, Count);
	unguard;
}

/*-----------------------------------------------------------------------------
	InstallDownload - Move the checked package from UDEMO_TMP_FILE into the cache.
	Downloads never go into the game folders: there a package can clash with
	an installed file of the same name in another folder (Credits.umx vs
	Credits.utx), while the cache keys every file by its GUID.
-----------------------------------------------------------------------------*/
static UBOOL InstallDownload(FString& Filename, FGuid& Guid)
{
	FString CacheFile = FString::Printf(TEXT("%ls") PATH_SEPARATOR TEXT("%ls%ls"), *GSys->CachePath, Guid.String(), *GSys->CacheExt);
	GLog->Logf(TEXT("Moving ") UDEMO_TMP_FILE TEXT(" to %ls"), *CacheFile);
	GFileManager->MakeDirectory(*GSys->CachePath, 1);
	if (!GFileManager->Move(*CacheFile, UDEMO_TMP_FILE, 1, 1))
	{
		GWarn->Logf(TEXT("Failed to move ") UDEMO_TMP_FILE TEXT(" to %ls"), *CacheFile);
		return FALSE;
	}

	// Name the file in cache.ini only once it is really there
	FConfigCacheIni CacheIni;
	FString IniName = FString::Printf(TEXT("%ls") PATH_SEPARATOR TEXT("cache.ini"), *GSys->CachePath);
	CacheIni.SetString(TEXT("Cache"), Guid.String(), *Filename, *IniName);
	return TRUE;
}

/*-----------------------------------------------------------------------------
	execSaveFile - Decompress the temporary file (the buffer to which all the
	chunks were appended), check it and then put it into the cache
-----------------------------------------------------------------------------*/
void UUZHandler::execSaveFile (FFrame& Stack, RESULT_DECL)
{ 
	guard (UUZHandler::execSaveFile);
	P_GET_UBOOL(bCache); // kept for the script interface: downloads always go to the cache
	P_FINISH;	
	
	// Close temp file	
	delete ((FArchive*)UzAr);	
	UzAr = NULL;

	// Reopen as file reader
	FArchive* Reader = GFileManager->CreateFileReader(UDEMO_UZ_TMP_FILE, FILEREAD_NoFail, GError);

	// Check the file signature
	INT Signature;
	UBOOL NewVer = false;
    guard(UZSignatureTest);
	*Reader << Signature;   
	if (Signature == 5678)
		NewVer = true;
	else if (Signature != 1234)
	{ 
		*(BYTE*)Result=3; 
		GWarn->Logf(TEXT("Downloaded file has invalid signature: %i"),Signature);
		delete Reader; 
		return;
	}
	unguard;

	// Get the filename. It comes from inside the download and only names the
	// package in cache.ini, so whatever stands in front of the bare name goes.
	*Reader << Filename;
	Filename = appFileBaseName(*Filename);
	GLog->Logf(TEXT("Beginning decompression sequence on '%s.uz'"),*Filename);
	if (!Filename.Len())
	{
		*(BYTE*)Result = 3;
		GWarn->Logf(TEXT("Downloaded file carries no file name"));
		delete Reader;
		return;
	}
	
	// Init the codec - Original codec broken in VC++ .NET
#if !UNREAL_TOURNAMENT_UTPG
	FFCodecFull Codec; 
	Codec.AddCodec(new FFCodecRLE); 
	Codec.AddCodec(new FFCodecBWT); 
	Codec.AddCodec(new FFCodecMTF); 
	if( NewVer ) 
		Codec.AddCodec(new FFCodecRLE); 
	Codec.AddCodec(new FFCodecHuffman); 
#else
	FCodecFull Codec; 
	Codec.AddCodec(new FCodecRLE); 
	Codec.AddCodec(new FCodecBWT); 
	Codec.AddCodec(new FCodecMTF); 
	if( NewVer ) 
		Codec.AddCodec(new FCodecRLE); 
	Codec.AddCodec(new FCodecHuffman); 
#endif
  
	// Decompress into a temporary file: nothing in place is touched until the
	// download has passed every check
	guard(Decompress);
	UzDeCompAr = GFileManager->CreateFileWriter(UDEMO_TMP_FILE, FILEWRITE_NoFail, GError);
	Codec.Decode( *Reader, *(FArchive*)UzDeCompAr );
	delete (FArchive*)UzDeCompAr;
	UzDeCompAr = NULL;
    delete Reader; 
	unguard;	

	// Delete temp file
	GLog->Logf(TEXT("Deleting temporary file: ") UDEMO_UZ_TMP_FILE);
	GFileManager->Delete(UDEMO_UZ_TMP_FILE, true, true);
	
	// Now check the file integrity - reopen file for reading
	guard(PackageTests);
	// Ignore int files	
	if (Filename.Mid(Filename.InStr(TEXT("."),true)).Locs() == TEXT(".int"))
	{
		GFileManager->Delete(UDEMO_TMP_FILE, true, true);
		*(BYTE*)Result = 0;
		return;
	}

	// Not int file => must be upackage
	Reader = GFileManager->CreateFileReader(UDEMO_TMP_FILE, FILEREAD_NoFail, GError );

	// Check Tag
	INT Tag;
	*Reader << Tag;
	if (Tag != 0x9E2A83C1)
	{ 
		*(BYTE*)Result=3;
		GWarn->Logf(TEXT("Download file is NOT a valid UTPackage (has tag: %x)"),Tag);
		delete Reader;
		GFileManager->Delete(UDEMO_TMP_FILE, true, true);
		return;
	}

	// Check GUID
	Reader->Seek(36);
	FGuid dGuid;
	*Reader << dGuid;
	if (dGuid != FileGUID)
	{ 
		*(BYTE*)Result=2;
		GWarn->Logf(TEXT("Download file's GUID (%s) does not match goal GUID (%s)"),dGuid.String(),FileGUID.String());
		delete Reader;
		GFileManager->Delete(UDEMO_TMP_FILE, true, true);
		return;
	}

	// Check Generations
	INT GenCount;
	*Reader << GenCount;
	delete Reader;
	if (GenCount < FileGen)
	{ 
		*(BYTE*)Result=1;
		GWarn->Logf(TEXT("Downloaded file has outdated generation (Goal: %i, downloaded: %i)"),FileGen,GenCount);
		return; // stays in UDEMO_TMP_FILE: the user can still force save it
	}

	if (!InstallDownload(Filename, dGuid))
	{
		*(BYTE*)Result = 3;
		return;
	}

	unguard;
	*(BYTE*)Result = 0;
	unguard;
}

/*-----------------------------------------------------------------------------
	execForceSave - Install a download that only failed the generation check
	(SaveFile left it in UDEMO_TMP_FILE, its GUID did match)
-----------------------------------------------------------------------------*/
void UUZHandler::execForceSave (FFrame& Stack, RESULT_DECL)
{ 
	guard (UUZHandler::execForceSave);
	P_GET_UBOOL(bCache); // kept for the script interface: downloads always go to the cache
	P_FINISH;

	if (GFileManager->FileSize(UDEMO_TMP_FILE) >= 0 && Filename.Len())
		InstallDownload(Filename, FileGUID);
	unguard
}

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
