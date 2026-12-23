// Regression coverage for ValveSoftware/source-sdk-2013#322.
// Standalone opt-in test: link with the SDK's tier1 bitbuf implementation.
#include "tier1/bitbuf.h"

#include <cstdio>
#include <limits>

int main()
{
	const int64 values[] = {
		0, 1, -1,
		static_cast<int64>(1) << 31,
		-(static_cast<int64>(1) << 31),
		static_cast<int64>(1) << 32,
		-(static_cast<int64>(1) << 32),
		static_cast<int64>(1) << 40,
		-(static_cast<int64>(1) << 40),
		(std::numeric_limits<int64>::max)(),
		(std::numeric_limits<int64>::min)()
	};

	for (const int64 expected : values)
	{
		uint32 buffer[4] = {}; // Bitbuf storage must be dword-aligned.
		bf_write writer(buffer, sizeof(buffer));
		writer.WriteSignedVarInt64(expected);
		if (writer.IsOverflowed()) return 1;

		bf_read reader(buffer, sizeof(buffer), writer.GetNumBitsWritten());
		const int64 actual = reader.ReadSignedVarInt64();
		if (reader.IsOverflowed() || actual != expected)
		{
			std::fprintf(stderr, "Signed VarInt64 round trip failed\n");
			return 1;
		}
	}

	return 0;
}
