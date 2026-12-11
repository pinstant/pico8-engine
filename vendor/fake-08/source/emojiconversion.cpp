
//
//  ZEPTO-8 — Fantasy console emulator
//
//  Copyright © 2016—2020 Sam Hocevar <sam@hocevar.net>
//
//  This program is free software. It comes without any warranty, to
//  the extent permitted by applicable law. You can redistribute it
//  and/or modify it under the terms of the Do What the Fuck You Want
//  to Public License, Version 2, as published by the WTFPL Task Force.
//  See http://www.wtfpl.net/ for more details.
//


// I know codecvt_utf8 is deprecated, but let’s hope C++ comes with a
// replacement before they actually remove the feature.
#define _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING 1


#ifdef PINSTANT
#include <cstdint>
#include <string>
#include <cstring>
#include <map>

#include "emojiconversion.h"

/* PINSTANT: the SDK has no <regex>, <codecvt> or <string_view>. Same tables,
   built by hand; utf8_to_pico8 matches the first multibyte glyph in table
   order at each position, as the upstream regex alternation did. */
static char const utf8_chars[] =
        "\0¹²³⁴⁵⁶⁷⁸\t\nᵇᶜ\rᵉᶠ▮■□⁙⁘‖◀▶「」¥•、。゛゜"
        " !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNO"
        "PQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~○"
        "█▒🐱⬇️░✽●♥☉웃⌂⬅️😐♪🅾️◆…➡️★⧗⬆️ˇ∧❎▤▥あいうえおか"
        "きくけこさしすせそたちつてとなにぬねのはひふへほまみむめもやゆよ"
        "らりるれろわをんっゃゅょアイウエオカキクケコサシスセソタチツテト"
        "ナニヌネノハヒフヘホマミムメモヤユヨラリルレロワヲンッャュョ◜◝";

static const char *p8_utf8[256];
static uint8_t p8_len[256];
static uint8_t multibyte_start[256];

static void p8_init()
{
    static bool done = false;
    if (done) return;
    done = true;
    const char *p = utf8_chars;
    for (int i = 0; i < 256; ++i)
    {
        uint8_t b = (uint8_t)*p;
        size_t len = b < 0x80 ? 1 : b < 0xe0 ? 2 : b < 0xf0 ? 3 : 4;
        if ((uint8_t)p[len] == 0xef && (uint8_t)p[len + 1] == 0xb8 && (uint8_t)p[len + 2] == 0x8f)
            len += 3; /* U+FE0F variation selector */
        p8_utf8[i] = p;
        p8_len[i] = (uint8_t)len;
        if (len > 1) multibyte_start[b] = 1;
        p += len;
    }
}

std::string charset::utf8_to_pico8(std::string const &str)
{
    p8_init();
    std::string ret;
    size_t n = str.size();
    const char *s = str.data();
    for (size_t i = 0; i < n; )
    {
        if (multibyte_start[(uint8_t)s[i]])
        {
            int hit = -1;
            for (int k = 0; k < 256; ++k)
                if (p8_len[k] > 1 && p8_len[k] <= n - i && memcmp(s + i, p8_utf8[k], p8_len[k]) == 0) { hit = k; break; }
            if (hit >= 0) { ret += (char)hit; i += p8_len[hit]; continue; }
        }
        ret += s[i++];
    }
    return ret;
}

std::string charset::pico8_to_utf8(std::string const &str)
{
    p8_init();
    std::string ret;
    for (uint8_t ch : str)
        ret.append(p8_utf8[ch], p8_len[ch]);
    return ret;
}

#else
#include <cstdint>
#include <locale>
#include <string>
#include <codecvt>
#include <cstring>
#include <regex>
#include <string_view>
#include <map>

#include "emojiconversion.h"


std::string_view charset::to_utf8[256];
std::u32string_view charset::to_utf32[256];

static uint8_t multibyte_start[256];
static std::map<std::string, uint8_t> to_pico8;
std::regex charset::utf8_regex = charset::static_init();

std::regex charset::static_init()
{
    std::wstring_convert<std::codecvt_utf8<char32_t>, char32_t> cvt;

    // The complete PICO-8 charmap, from 0 to 255. We cannot just store
    // codepoints because some emoji glyphs are combinations of several
    // codepoints, e.g. ⬇️ is U+2B07 (down arrow) + U+FE0F (variation
    // selector-16).
    static char const utf8_chars[] =
        "\0¹²³⁴⁵⁶⁷⁸\t\nᵇᶜ\rᵉᶠ▮■□⁙⁘‖◀▶「」¥•、。゛゜"
        " !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNO"
        "PQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~○"
        "█▒🐱⬇️░✽●♥☉웃⌂⬅️😐♪🅾️◆…➡️★⧗⬆️ˇ∧❎▤▥あいうえおか"
        "きくけこさしすせそたちつてとなにぬねのはひふへほまみむめもやゆよ"
        "らりるれろわをんっゃゅょアイウエオカキクケコサシスセソタチツテト"
        "ナニヌネノハヒフヘホマミムメモヤユヨラリルレロワヲンッャュョ◜◝";
    static auto utf32_chars = cvt.from_bytes(utf8_chars, &utf8_chars[sizeof(utf8_chars)]);

    // Create all sorts of lookup tables for PICO-8 character conversions
    char const *p8 = utf8_chars;
    auto const *p32 = (char32_t const *)utf32_chars.data();
    std::string regex("(");
    for (int i = 0; i < 256; ++i)
    {
        size_t len32 = p32[1] == 0xfe0f ? 2 : 1;
        size_t len8 = ((0xe5000000 >> ((*p8 >> 3) & 0x1e)) & 3) + len32 * len32;
        to_utf8[i] = std::string_view(p8, len8);
        to_utf32[i] = std::u32string_view(p32, len32);
        to_pico8[std::string(p8, len8)] = i;

        // Build a regex that lets us do faster (maybe?) UTF-8 conversions
        if (len8 > 1)
        {
            multibyte_start[(uint8_t)*p8] = 1;
            regex += std::string(p8, len8) + '|';
        }

        p8 += len8;
        p32 += len32;
    }
    regex += ')'; // Fall back to an empty match on purpose

    return std::regex(regex);
}

std::string charset::utf8_to_pico8(std::string const &str)
{
    std::string ret;
    std::smatch sm;

    for (auto p = str.begin(); p != str.end(); )
    {
        // Only pass known start characters through the expensive regex
        if (multibyte_start[(uint8_t)*p]
             && std::regex_search(p, str.end(), sm, utf8_regex)
             && sm.length() > 1)
        {
            ret += to_pico8[sm.str()];
            p += sm.length();
        }
        else
        {
            ret += *p++;
        }
    }

    return ret;
}

std::string charset::pico8_to_utf8(std::string const &str)
{
    std::string ret;
    for (uint8_t ch : str)
        ret += std::string(to_utf8[ch]);
    return ret;
}



#endif

std::string charset::upper_to_emoji(std::string str)
{

	std::map<std::string,std::string> uemap = {
		{"A","█"},
		{"B","▒"},
		{"C","🐱"},
		{"D","⬇️"},
		{"E","░"},
		{"F","✽"},
		{"G","●"},
		{"H","♥"},
		{"I","☉"},
		{"J","웃"},
		{"K","⌂"},
		{"L","⬅️"},
		{"M","😐"},
		{"N","♪"},
		{"O","🅾️"},
		{"P","◆"},
		{"Q","…"},
		{"R","➡️"},
		{"S","★"},
		{"T","⧗"},
		{"U","⬆️"},
		{"V","ˇ"},
		{"W","∧"},
		{"X","❎"},
		{"Y","▤"},
		{"Z","▥"}
	};
	
	
	std::string newstring = "";
	
	for(unsigned i = 0; i < str.length(); i++){
		
		std::string c = "";
		c += str.at(i);
		auto loc = uemap.find(c);
		
		if(loc == uemap.end()){
			newstring += c;
			
		}else{
			newstring += uemap.at(c);
		}
	}
	
    return charset::utf8_to_pico8(newstring);
}
