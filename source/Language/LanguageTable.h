#pragma once

namespace Lang
{
	const int NUM_TABLE_LANGUAGES = 9;

	struct TableEntry
	{
		const char* key;
		const char* text[NUM_TABLE_LANGUAGES];	// UTF-8, in Lang::Language order
	};

	extern const TableEntry g_table[];
	extern const size_t g_tableSize;
}
