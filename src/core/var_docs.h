#pragma once
#include <string>

namespace tc_docs
{
	struct VarInfo
	{
		const char* summary; // Plain-English explanation of what the variable controls
		const char* range;   // Typical value range or unit hint
	};

	VarInfo describeVariable(const std::string& name);
}
