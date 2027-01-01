//========= Copyright Valve Corporation, All rights reserved. ============//

#include "cbase.h"
#include "localization_provider.h"
#include "filesystem.h"
#include "tier1/utlbuffer.h"
#include "tier1/utlvector.h"
#include "tier1/utlstring.h"

enum { kScratchBufferSize = 1024 };



// ----------------------------------------------------------------------------
// Find a localized string, but return something safe if the key is null or the localized
// string is missing.
// ----------------------------------------------------------------------------
locchar_t* CLocalizationProvider::FindSafe( const char* pchKey ) const
{
	if ( pchKey )
	{
		locchar_t* wszLocalized = Find( pchKey );
		if ( !wszLocalized )
		{
			return const_cast<locchar_t*>(LOCCHAR(""));
		}
		else
		{
			return wszLocalized;
		}
	}
	else
	{
		return const_cast<locchar_t*>(LOCCHAR(""));
	}
}


CLocalizationProvider *GLocalizationProvider() 
{
	static CVGUILocalizationProvider g_VGUILocalizationProvider;
	return &g_VGUILocalizationProvider;
}

// vgui localization implementation

CVGUILocalizationProvider::CVGUILocalizationProvider()
{

}

locchar_t *CVGUILocalizationProvider::Find( const char *pchKey ) const
{
	return (locchar_t*)g_pVGuiLocalize->Find( pchKey );
}

void CVGUILocalizationProvider::ConvertLoccharToANSI( const locchar_t *loc_In, CUtlConstString *out_ansi ) const
{
	char ansi_Scratch[kScratchBufferSize];

	g_pVGuiLocalize->ConvertUnicodeToANSI( loc_In, ansi_Scratch, kScratchBufferSize );
	*out_ansi = ansi_Scratch;
}

void CVGUILocalizationProvider::ConvertLoccharToUnicode( const locchar_t *loc_In, CUtlConstWideString *out_unicode ) const
{
	*out_unicode = loc_In;
}

void CVGUILocalizationProvider::ConvertUTF8ToLocchar( const char *utf8_In, CUtlConstStringBase<locchar_t> *out_loc ) const
{
	locchar_t loc_Scratch[kScratchBufferSize];

	V_UTF8ToUnicode( utf8_In, loc_Scratch, kScratchBufferSize );
	*out_loc = loc_Scratch;
}

void CVGUILocalizationProvider::ConvertUTF8ToLocchar( const char *utf8, locchar_t *locchar, int loccharBufferSize ) const
{
	V_UTF8ToUnicode( utf8, locchar, loccharBufferSize );
}

int CVGUILocalizationProvider::ConvertLoccharToANSI( const locchar_t *loc, char *ansi, int ansiBufferSize ) const
{
	return g_pVGuiLocalize->ConvertUnicodeToANSI( loc, ansi, ansiBufferSize );
}

int CVGUILocalizationProvider::ConvertLoccharToUnicode( const locchar_t *loc, wchar_t *unicode, int unicodeBufferSize ) const
{
	Q_wcsncpy( unicode, loc, unicodeBufferSize );
	return 0;
}




// Market hashes use English, independently of the currently selected UI language.
static KeyValues *LoadMarketLocalizationFile( const char *pszPath )
{
	CUtlBuffer file;
	if ( !g_pFullFileSystem || !g_pFullFileSystem->ReadFile( pszPath, "GAME", file ) || file.TellPut() == 0 )
		return NULL;

	const unsigned char *pBytes = (const unsigned char *)file.Base();
	const int nBytes = file.TellPut();
	CUtlVector<char> utf8;

	// Localization resources can be UTF-16 (with BOM); KeyValues expects UTF-8.
	if ( nBytes >= 2 && ( ( pBytes[0] == 0xff && pBytes[1] == 0xfe ) ||
		( pBytes[0] == 0xfe && pBytes[1] == 0xff ) ) )
	{
		if ( ( nBytes - 2 ) % 2 )
			return NULL;

		const bool bLittleEndian = pBytes[0] == 0xff;
		CUtlVector<uchar16> utf16;
		utf16.SetCount( ( nBytes - 2 ) / 2 );
		for ( int i = 0; i < utf16.Count(); ++i )
		{
			const int j = 2 + i * 2;
			utf16[i] = bLittleEndian ? pBytes[j] | ( pBytes[j + 1] << 8 ) : ( pBytes[j] << 8 ) | pBytes[j + 1];
		}

		const int nUTF8Bytes = Q_UTF16CharsToUTF8( utf16.Base(), utf16.Count(), NULL, 0 );
		if ( nUTF8Bytes <= 0 )
			return NULL;
		utf8.SetCount( nUTF8Bytes );
		Q_UTF16CharsToUTF8( utf16.Base(), utf16.Count(), utf8.Base(), utf8.Count() );
	}
	else
	{
		const int nOffset = nBytes >= 3 && pBytes[0] == 0xef && pBytes[1] == 0xbb && pBytes[2] == 0xbf ? 3 : 0;
		utf8.SetCount( nBytes - nOffset + 1 );
		V_memcpy( utf8.Base(), pBytes + nOffset, nBytes - nOffset );
		utf8[utf8.Count() - 1] = '\0';
	}

	KeyValues *pLang = new KeyValues( "lang" );
	pLang->UsesEscapeSequences( true );
	if ( !pLang->LoadFromBuffer( pszPath, utf8.Base(), g_pFullFileSystem, "GAME" ) || !pLang->FindKey( "Tokens", false ) )
	{
		pLang->deleteThis();
		return NULL;
	}
	return pLang;
}

class CMarketLocalizationProvider : public CVGUILocalizationProvider
{
public:
	CMarketLocalizationProvider()
		: m_pTF( LoadMarketLocalizationFile( "resource/tf_english.txt" ) )
		, m_pProtoDefs( LoadMarketLocalizationFile( "resource/tf_proto_obj_defs_english.txt" ) )
	{
		if ( !IsLoaded() )
			Warning( "View on Market: failed to load English resource files. Using current language.\n" );
	}

	~CMarketLocalizationProvider()
	{
		if ( m_pTF )
			m_pTF->deleteThis();
		if ( m_pProtoDefs )
			m_pProtoDefs->deleteThis();
	}

	bool IsLoaded() const { return m_pTF && m_pProtoDefs; }
	ELanguage GetELang() const override { return k_Lang_English; }

	locchar_t *Find( const char *pchKey ) const override
	{
		if ( !pchKey )
			return NULL;
		if ( *pchKey == '#' )
			++pchKey;

		KeyValues *pToken = m_pTF ? m_pTF->FindKey( "Tokens" )->FindKey( pchKey, false ) : NULL;
		if ( !pToken && m_pProtoDefs )
			pToken = m_pProtoDefs->FindKey( "Tokens" )->FindKey( pchKey, false );
		return pToken ? const_cast<locchar_t *>( pToken->GetWString() ) : NULL;
	}

private:
	KeyValues *m_pTF;
	KeyValues *m_pProtoDefs;
};

const CLocalizationProvider *GMarketLocalizationProvider()
{
	static CMarketLocalizationProvider provider;
	return provider.IsLoaded() ? &provider : GLocalizationProvider();
}

bool BuildMarketListingURL( CUtlString &url, const char *pszPrefix, int nAppID, const locchar_t *pMarketName )
{
	if ( !pMarketName || !*pMarketName )
		return false;

	CStrAutoEncode utf8( pMarketName );
	const char *pszName = utf8.ToString();
	const int nLength = V_strlen( pszName );
	CUtlVector<char> encoded;
	encoded.SetCount( nLength * 3 + 1 );
	Q_URLEncodeRaw( encoded.Base(), encoded.Count(), pszName, nLength );
	url.Format( "https://%ssteamcommunity.com/market/listings/%d/%s", pszPrefix, nAppID, encoded.Base() );
	return true;
}
