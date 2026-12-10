/**
 * @file rhythm_simfile.cpp
 * @brief Loads StepMania .sm simfiles into note timings for the rhythm minigame.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "rhythm_simfile.h"

#include "tier0/valve_minmax_off.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <limits>
#include "tier0/valve_minmax_on.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

namespace Rhythm
{
namespace
{
	struct Tag
	{
		std::string name;  ///< Upper-cased, without the '#'.
		std::string value;
	};

	/// A beat-keyed value: a BPM change (value = BPM) or a stop (value = seconds).
	struct BeatValue
	{
		double beat;
		double value;
	};

	std::string Trim( const std::string &str )
	{
		const auto isSpace = []( unsigned char ch ) { return std::isspace( ch ) != 0; };
		auto first = std::find_if_not( str.begin(), str.end(), isSpace );
		auto last = std::find_if_not( str.rbegin(), str.rend(), isSpace ).base();
		return ( first < last ) ? std::string( first, last ) : std::string();
	}

	bool EqualsNoCase( const std::string &a, const std::string &b )
	{
		return a.size() == b.size() &&
		       std::equal( a.begin(), a.end(), b.begin(), []( unsigned char x, unsigned char y )
		       {
			       return std::tolower( x ) == std::tolower( y );
		       } );
	}

	/// Splits on `delim`. With maxParts > 0, the last part keeps the remainder unsplit.
	std::vector<std::string> Split( const std::string &str, char delim, size_t maxParts = 0 )
	{
		std::vector<std::string> parts;
		size_t start = 0;
		while ( true )
		{
			if ( maxParts && parts.size() + 1 == maxParts )
			{
				parts.push_back( str.substr( start ) );
				break;
			}

			const size_t end = str.find( delim, start );
			if ( end == std::string::npos )
			{
				parts.push_back( str.substr( start ) );
				break;
			}

			parts.push_back( str.substr( start, end - start ) );
			start = end + 1;
		}
		return parts;
	}

	std::string StripComments( const std::string &text )
	{
		std::string result;
		result.reserve( text.size() );

		size_t pos = 0;
		while ( pos < text.size() )
		{
			const size_t comment = text.find( "//", pos );
			if ( comment == std::string::npos )
			{
				result.append( text, pos, std::string::npos );
				break;
			}

			result.append( text, pos, comment - pos );
			const size_t lineEnd = text.find( '\n', comment );
			if ( lineEnd == std::string::npos )
				break;
			pos = lineEnd; // keep the newline itself
		}
		return result;
	}

	/// Reads every `#NAME:value;` tag. Values may span lines, and #NOTES values contain ':'.
	std::vector<Tag> ParseTags( const std::string &text )
	{
		std::vector<Tag> tags;
		size_t pos = 0;
		while ( ( pos = text.find( '#', pos ) ) != std::string::npos )
		{
			const size_t colon = text.find( ':', pos );
			if ( colon == std::string::npos )
				break;

			size_t semicolon = text.find( ';', colon );
			if ( semicolon == std::string::npos )
				semicolon = text.size();

			Tag tag;
			tag.name = Trim( text.substr( pos + 1, colon - pos - 1 ) );
			std::transform( tag.name.begin(), tag.name.end(), tag.name.begin(), []( unsigned char ch ) { return (char)std::toupper( ch ); } );
			tag.value = text.substr( colon + 1, semicolon - colon - 1 );
			tags.push_back( std::move( tag ) );

			pos = semicolon;
		}
		return tags;
	}

	/// Parses "beat=value,beat=value,..." lists used by #BPMS and #STOPS.
	std::vector<BeatValue> ParseBeatValues( const std::string &value )
	{
		std::vector<BeatValue> result;
		for ( const std::string &entry : Split( value, ',' ) )
		{
			const auto pair = Split( entry, '=' );
			if ( pair.size() != 2 || Trim( pair[0] ).empty() )
				continue;

			result.push_back( { std::atof( pair[0].c_str() ), std::atof( pair[1].c_str() ) } );
		}
		return result;
	}

	class TimingData
	{
	public:
		TimingData( std::vector<BeatValue> bpms, std::vector<BeatValue> stops, double offset )
			: m_bpms( std::move( bpms ) ), m_stops( std::move( stops ) ), m_offset( offset )
		{
			const auto byBeat = []( const BeatValue &a, const BeatValue &b ) { return a.beat < b.beat; };
			std::stable_sort( m_bpms.begin(), m_bpms.end(), byBeat );
			std::stable_sort( m_stops.begin(), m_stops.end(), byBeat );
		}

		/// Seconds from the start of the music at which `beat` occurs.
		double BeatToSeconds( double beat ) const
		{
			double seconds = 0.0;

			if ( beat < 0.0 )
			{
				seconds = beat * 60.0 / m_bpms.front().value;
			}
			else
			{
				// Each BPM segment runs until the next one starts. The first applies from beat 0.
				for ( size_t i = 0; i < m_bpms.size(); ++i )
				{
					const double segStart = ( i == 0 ) ? 0.0 : m_bpms[i].beat;
					const double segEnd = ( i + 1 < m_bpms.size() ) ? m_bpms[i + 1].beat : std::numeric_limits<double>::infinity();
					if ( beat <= segStart )
						break;

					seconds += ( std::min( beat, segEnd ) - segStart ) * 60.0 / m_bpms[i].value;
				}
			}

			// A stop pauses the chart after the notes on its beat, so only earlier stops count.
			for ( const BeatValue &stop : m_stops )
			{
				if ( stop.beat < beat )
					seconds += stop.value;
			}

			// #OFFSET is the negated time of beat 0 in the music file.
			return seconds - m_offset;
		}

	private:
		std::vector<BeatValue> m_bpms;
		std::vector<BeatValue> m_stops;
		double m_offset;
	};

	bool ParseNoteData( const std::string &noteData, const TimingData &timing, std::vector<Note> &notes, std::string &error )
	{
		int openHold[NUM_COLUMNS];
		std::fill( std::begin( openHold ), std::end( openHold ), -1 );

		const auto measures = Split( noteData, ',' );
		for ( size_t measure = 0; measure < measures.size(); ++measure )
		{
			std::vector<std::string> rows;
			for ( const std::string &line : Split( measures[measure], '\n' ) )
			{
				std::string row = Trim( line );
				if ( !row.empty() )
					rows.push_back( std::move( row ) );
			}

			for ( size_t r = 0; r < rows.size(); ++r )
			{
				const std::string &row = rows[r];
				if ( row.size() != NUM_COLUMNS )
				{
					error = "measure " + std::to_string( measure ) + " has a row with " + std::to_string( row.size() ) +
					        " columns, expected " + std::to_string( NUM_COLUMNS );
					return false;
				}

				const double beat = 4.0 * measure + 4.0 * r / rows.size();
				const double time = timing.BeatToSeconds( beat );

				for ( int column = 0; column < NUM_COLUMNS; ++column )
				{
					switch ( row[column] )
					{
					case '1': // tap
						notes.push_back( { column, time, time, false } );
						break;

					case '2': // hold head
					case '4': // roll head, played as a hold
						openHold[column] = (int)notes.size();
						notes.push_back( { column, time, time, true } );
						break;

					case '3': // hold/roll tail
						if ( openHold[column] >= 0 )
						{
							notes[openHold[column]].endTime = time;
							openHold[column] = -1;
						}
						break;

					default: // '0' empty, 'M' mine, 'L' lift, 'F' fake, 'K' keysound, ...
						break;
					}
				}
			}
		}

		// A hold with no tail is just a tap.
		for ( int column = 0; column < NUM_COLUMNS; ++column )
		{
			if ( openHold[column] >= 0 )
				notes[openHold[column]].isHold = false;
		}

		std::stable_sort( notes.begin(), notes.end(), []( const Note &a, const Note &b ) { return a.time < b.time; } );
		return true;
	}
}

bool LoadChart( const std::string &smText, const std::string &difficulty, Chart &out, std::string &error )
{
	double offset = 0.0;
	std::vector<BeatValue> bpms;
	std::vector<BeatValue> stops;
	std::vector<std::string> noteSections;

	out = Chart();

	for ( const Tag &tag : ParseTags( StripComments( smText ) ) )
	{
		if ( tag.name == "OFFSET" )
		{
			offset = std::atof( tag.value.c_str() );
		}
		else if ( tag.name == "BPMS" )
		{
			bpms = ParseBeatValues( tag.value );
		}
		else if ( tag.name == "STOPS" || tag.name == "FREEZES" )
		{
			const auto parsed = ParseBeatValues( tag.value );
			stops.insert( stops.end(), parsed.begin(), parsed.end() );
		}
		else if ( tag.name == "TITLE" )
		{
			out.title = Trim( tag.value );
		}
		else if ( tag.name == "MUSIC" )
		{
			out.musicFile = Trim( tag.value );
		}
		else if ( tag.name == "NOTES" )
		{
			noteSections.push_back( tag.value );
		}
	}

	if ( bpms.empty() )
	{
		error = "no #BPMS";
		return false;
	}

	for ( const BeatValue &bpm : bpms )
	{
		if ( bpm.value <= 0.0 )
		{
			error = "zero or negative BPMs (warps) are not supported";
			return false;
		}
	}

	const TimingData timing( std::move( bpms ), std::move( stops ), offset );

	std::string available;
	for ( const std::string &section : noteSections )
	{
		// type : description : difficulty : meter : radar values : note data
		const auto fields = Split( section, ':', 6 );
		if ( fields.size() < 6 || !EqualsNoCase( Trim( fields[0] ), "dance-single" ) )
			continue;

		const std::string chartDifficulty = Trim( fields[2] );
		available += ( available.empty() ? "" : ", " ) + chartDifficulty;

		if ( !EqualsNoCase( chartDifficulty, difficulty ) )
			continue;

		out.difficulty = chartDifficulty;
		if ( !ParseNoteData( fields[5], timing, out.notes, error ) )
			return false;

		if ( out.notes.empty() )
		{
			error = "the " + chartDifficulty + " chart has no notes";
			return false;
		}
		return true;
	}

	error = available.empty()
		? "no dance-single charts"
		: "no dance-single '" + difficulty + "' chart (available: " + available + ")";
	return false;
}
}
