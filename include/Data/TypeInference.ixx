module;

#include <vector>

export module Data.TypeInference;

import Data.ColumnType;
import Core.ArtifactString;

export namespace ArtifactCore {

class TypeInference {
public:
    static ColumnType inferFromValues(const std::vector<String>& values);
};

} // namespace ArtifactCore
