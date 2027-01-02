// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "micatune/appcore/models.h"

namespace micatune::appcore {

class ICoverCache {
public:
    virtual ~ICoverCache() = default;
    virtual bool Delete(playback::TrackId track_id) noexcept = 0;
};

} // namespace micatune::appcore
