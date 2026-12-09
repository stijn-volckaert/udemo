/*=============================================================================
	UDNotify.cpp: Demo Reader. Handles Pendinglevel stuff

	Revision history:
		* Created by UsAaR33		
		* Anth: Cleaned up, made some cross-platform modifications
		* Anth: Linux FURL is borked. Added a hack for that...
=============================================================================*/

/*-----------------------------------------------------------------------------
	Includes/Definitions
-----------------------------------------------------------------------------*/
#include "udemoprivate.h"

/*-----------------------------------------------------------------------------
	UDemoPlayPendingLevel implementation.
-----------------------------------------------------------------------------*/
UDReader::UDReader( UEngine* InEngine, const FURL& InURL, Uudnative * Control )
:	ULevelBase( InEngine, InURL )
{
	guard(UDReader::UDReader);
	Controller=Control;

	// Try to create demo playback driver.
	UClass* DemoDriverClass = StaticLoadClass( UNetDriver::StaticClass(), NULL, TEXT("Engine.DemoRecDriver"), NULL, LOAD_NoFail, NULL );
	DemoRecDriver = ConstructObject<UNetDriver>( DemoDriverClass );
	if( !DemoRecDriver->InitConnect( this, URL, Error ) )
	{
		delete DemoRecDriver;
		DemoRecDriver = NULL;
	}

	unguard;
}

/*-----------------------------------------------------------------------------
	NotifyGetLevel - Not needed
-----------------------------------------------------------------------------*/
ULevel* UDReader::NotifyGetLevel()
{
	guard(UDReader::NotifyGetLevel);
	return NULL;
	unguard;
}

/*-----------------------------------------------------------------------------
	getTime - Calculate time and frames in the demo
-----------------------------------------------------------------------------*/
void UDReader::getTime(double * time, int * frames)
{
	guard(UDReader::getTime);
	FArchive*FileAr;
	guard(FileArProcess);
	FileAr =  static_cast<UDemoRecDriver*>(DemoRecDriver)->FileAr;
	if (!FileAr)
	{
		GLog->Logf(TEXT("error.. FARCHIVE COULD NOT BE READ FROM DEMO!"));
		return;
	}
	unguard;
	//DOUBLE oldtime;
	FTime ftime;
	int seekTo;
	DWORD PacketBytes; 
	while (!FileAr->AtEnd() && !FileAr->IsError() ){  //loop until done
		*FileAr << *frames;
		if (FileAr->AtEnd() || FileAr->IsError())
			break;
		*FileAr << ftime;
		//GLog->Logf(TEXT("time is %f"),ftime.GetFloat());
		if (FileAr->AtEnd() || FileAr->IsError())
			break;
		*FileAr << PacketBytes;
		if (FileAr->AtEnd() || FileAr->IsError() || PacketBytes > UDEMO_MAX_PACKET)
			break;
		seekTo=FileAr->Tell() + PacketBytes;
		if (seekTo>FileAr->TotalSize()) //stops crashes on truncated demos
			break;
		FileAr->Seek(seekTo); //move ahead by packetbytes
	}
	*time=ftime.GetFloat();	
	
	unguard;
}

/*-----------------------------------------------------------------------------
	NotifyReceivedText - Needed for packagelist
-----------------------------------------------------------------------------*/
void UDReader::NotifyReceivedText( UNetConnection* Connection, const TCHAR* Text )
{
	guard(UDReader::NotifyReceivedText);

	GLog->Logf(TEXT("Received Text: %s from Connection %s"),Text,Connection->GetFullName());

	if( ParseCommand( &Text, TEXT("USES") ) )
	{
		// Dependency information.
		// The fields come from the demo and may be missing, and appFindPackageFile
		// fills Filename only for an installed package
		TCHAR Filename[256]=TEXT("");
		int FileSize=0;
		TCHAR PackageName[NAME_SIZE]=TEXT("");
		FString FName;
		FGuid Guid(0,0,0,0);
		int Gen=0;
		Parse( Text, TEXT("GUID="), Guid );
		Parse( Text, TEXT("SIZE="), FileSize );
		Parse( Text, TEXT("PKG="), &PackageName[0], ARRAY_COUNT(PackageName));
		Parse( Text, TEXT("FNAME="), FName);
		Parse( Text, TEXT("GEN="), Gen);
		const UBOOL Installed = appFindPackageFile(&PackageName[0], &Guid, &Filename[0]);
		if (FName == TEXT("") || FName.Right(4) == TEXT(".uxx")) //old version or cache file
		{
			if (Installed && FString(&Filename[0]).Right(4) != TEXT(".uxx"))
				FName = appFileBaseName(&Filename[0]);
			else
			{
				FConfigCacheIni CacheIni;
				TMultiMap<FString, FString>* Sec = CacheIni.GetSectionPrivate(TEXT("Cache"), 0, 1, 
					*(FString::Printf(TEXT("%ls") PATH_SEPARATOR TEXT("cache.ini"), *GSys->CachePath)));
				if (Sec)
				{
					const FString* CachedEntry = Sec->Find(FName.Left(FName.Len() - 4));
					if (CachedEntry)
					{
						FString CachedFile = *CachedEntry;
						const INT ExtPos = CachedFile.InStr(TEXT("."));
						if (ExtPos != -1)
							CachedFile = CachedFile.Left(ExtPos);
						if (CachedFile == &PackageName[0])
							FName = *CachedEntry;
					}
				}
			}
		}
		if (FName == TEXT("") || FName.Right(4) == TEXT(".uxx")) //old version or cache file
			FName = &PackageName[0];
		Controller->eventPackageRequired(FName, FileSize, Installed, Guid, Gen, appStrstr(&Filename[0], TEXT(".uxx")) != NULL);
		//note: filename out returns file path!  if it is in cache, there is no .uxx at end and gives Guid!
	}
	
	//Kill:
	else if( ParseCommand( &Text, TEXT("WELCOME") ) )
	{
		FURL URL;
	
		// Parse welcome message.
		Parse( Text, TEXT("LEVEL="), URL.Map );
		FString ServerDemo;
		int frames=0;
		double time=0.0;
		getTime(&time,&frames);
		Controller->eventDemoReadDone(URL.Map,Parse( Text, TEXT("SERVERDEMO"), ServerDemo),time,frames );
		guard(Closing);
		DemoRecDriver->LowLevelDestroy();
		DemoRecDriver->Notify=NULL;
		DemoRecDriver=NULL;
		Controller->DemoDriver=NULL;
		delete this;
		unguard;
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	Destroy - Kill the demo driver
-----------------------------------------------------------------------------*/
void UDReader::Destroy()
{
	Controller->DemoDriver=NULL;
	Super::Destroy();
}

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
