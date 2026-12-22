#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

namespace ForgeCore
{

inline std::string ToLowerAscii(std::string_view Input)
{
	std::string Out;
	Out.reserve(Input.size());
	for (unsigned char C : Input)
	{
		Out.push_back(static_cast<char>(std::tolower(C)));
	}
	return Out;
}

inline bool EndsWithIgnoreCase(std::string_view Str, std::string_view Suffix)
{
	if (Suffix.size() > Str.size())
	{
		return false;
	}
	const size_t Offset = Str.size() - Suffix.size();
	for (size_t i = 0; i < Suffix.size(); ++i)
	{
		const unsigned char A = static_cast<unsigned char>(Str[Offset + i]);
		const unsigned char B = static_cast<unsigned char>(Suffix[i]);
		if (std::tolower(A) != std::tolower(B))
		{
			return false;
		}
	}
	return true;
}

inline std::string GuessMimeType(std::string_view Path)
{
	if (EndsWithIgnoreCase(Path, ".html") || EndsWithIgnoreCase(Path, ".htm"))
	{
		return "text/html; charset=utf-8";
	}
	if (EndsWithIgnoreCase(Path, ".js") || EndsWithIgnoreCase(Path, ".mjs"))
	{
		return "application/javascript; charset=utf-8";
	}
	if (EndsWithIgnoreCase(Path, ".css"))
	{
		return "text/css; charset=utf-8";
	}
	if (EndsWithIgnoreCase(Path, ".wasm"))
	{
		return "application/wasm";
	}
	if (EndsWithIgnoreCase(Path, ".json"))
	{
		return "application/json; charset=utf-8";
	}
	if (EndsWithIgnoreCase(Path, ".png"))
	{
		return "image/png";
	}
	if (EndsWithIgnoreCase(Path, ".svg"))
	{
		return "image/svg+xml";
	}
	if (EndsWithIgnoreCase(Path, ".webp"))
	{
		return "image/webp";
	}
	if (EndsWithIgnoreCase(Path, ".woff2"))
	{
		return "font/woff2";
	}
	return "application/octet-stream";
}

inline bool IsSafeRelativeAssetPath(std::string_view RelPath)
{
	if (RelPath.empty())
	{
		return false;
	}
	if (RelPath.front() == '/' || RelPath.front() == '\\')
	{
		return false;
	}
	if (RelPath.find('\0') != std::string_view::npos)
	{
		return false;
	}
	if (RelPath.find('\\') != std::string_view::npos)
	{
		return false;
	}
	if (RelPath.find(':') != std::string_view::npos)
	{
		return false;
	}

	// Reject any path segment equal to ".." or "."
	size_t Pos = 0;
	while (Pos < RelPath.size())
	{
		const size_t Next = RelPath.find('/', Pos);
		const std::string_view Seg = (Next == std::string_view::npos)
			? RelPath.substr(Pos)
			: RelPath.substr(Pos, Next - Pos);
		if (Seg == ".." || Seg == ".")
		{
			return false;
		}
		if (Next == std::string_view::npos)
		{
			break;
		}
		Pos = Next + 1;
	}
	return true;
}

inline std::string SanitizeSessionFilename(std::string_view SessionName)
{
	std::string Out;
	Out.reserve(SessionName.size());
	for (unsigned char C : SessionName)
	{
		if (std::isalnum(C) || C == '-' || C == '_')
		{
			Out.push_back(static_cast<char>(C));
		}
		else if (C == ' ')
		{
			Out.push_back('_');
		}
	}
	if (Out.empty())
	{
		return "default_session";
	}
	if (Out.size() > 64)
	{
		Out.resize(64);
	}
	return Out;
}

/**
 * Satisfactory conveyor speed mSpeed is in cm/s where 1 item occupies 120 cm
 * => items/min = (mSpeed / 120) * 60 = mSpeed / 2.0.
 */
inline double ComputeBeltRatePerMin(double SpeedCmPerSec)
{
	if (!std::isfinite(SpeedCmPerSec) || SpeedCmPerSec <= 0.0)
	{
		return 60.0;
	}
	return std::round((SpeedCmPerSec / 2.0) * 100.0) / 100.0;
}

/**
 * Satisfactory pipeline flow limit mFlowLimit is in m^3/s
 * => m^3/min = mFlowLimit * 60.0.
 */
inline double ComputePipeRatePerMin(double FlowLimitM3PerSec)
{
	if (!std::isfinite(FlowLimitM3PerSec) || FlowLimitM3PerSec <= 0.0)
	{
		return 300.0;
	}
	return std::round((FlowLimitM3PerSec * 60.0) * 100.0) / 100.0;
}

/**
 * Satisfactory stores fluid & gas ingredient/product amounts in milliliters (1000 = 1 m^3).
 */
inline double ConvertIngredientAmount(int32_t RawAmount, bool bIsFluidOrGas)
{
	if (RawAmount <= 0)
	{
		return 0.0;
	}
	return bIsFluidOrGas ? (static_cast<double>(RawAmount) / 1000.0) : static_cast<double>(RawAmount);
}

inline std::string InferLogisticsRole(std::string_view ClassName, std::string_view DisplayName)
{
	const std::string Cls = ToLowerAscii(ClassName);
	const std::string Name = ToLowerAscii(DisplayName);

	if (Cls.find("resourcesink") != std::string::npos || Name.find("awesome sink") != std::string::npos)
	{
		return "sink_awesome";
	}
	if (Cls.find("storagecontainer") != std::string::npos || Cls.find("storageintegrated") != std::string::npos ||
		Cls.find("industrialfluidbuffer") != std::string::npos || Cls.find("pipestorage") != std::string::npos)
	{
		return "sink_storage";
	}
	if (Cls.find("prioritymerger") != std::string::npos || Name.find("priority merger") != std::string::npos)
	{
		return "priority_merger";
	}
	if (Cls.find("splitter") != std::string::npos)
	{
		if (Cls.find("rate") != std::string::npos || Name.find("rate splitter") != std::string::npos)
		{
			return "rate_splitter";
		}
		if (Cls.find("smart") != std::string::npos || Cls.find("programmable") != std::string::npos ||
			Name.find("smart splitter") != std::string::npos || Name.find("programmable splitter") != std::string::npos)
		{
			return "priority_splitter";
		}
		return "splitter";
	}
	if (Cls.find("merger") != std::string::npos)
	{
		return "merger";
	}
	return "";
}

} // namespace ForgeCore
