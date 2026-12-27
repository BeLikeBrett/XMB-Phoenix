/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/. */

module;

#include <cstdint>
#include <memory>

export module dreamrender:gamescope_surface_provider;

import :surface_provider;

namespace dreamrender {

/*
 * A see-through window over whatever gamescope is showing, the way Steam puts its
 * own menu over a game: an ordinary X window that says it is an overlay.
 *
 * It stays mapped for good. gamescope goes on painting the last picture of an
 * overlay that was unmapped, so out of sight means fully transparent instead, and
 * the keyboard and the mouse go to what is below.
 */
export class gamescope_surface_provider final : public sdl_surface_provider {
    public:
        gamescope_surface_provider();
        ~gamescope_surface_provider() override;

        surface_geometry create(const surface_config& config) override;
        bool can_hide() const override { return true; }
        void hide() override;
        surface_geometry show() override;
        void presented() override;

    private:
        void set(const char* atom, std::uint32_t value);
        void appear(bool on);

        struct impl;
        std::unique_ptr<impl> self;
        int waiting = 0;        // pictures to go until it may be seen
        bool first = true;      // the surface made while starting is never seen
};

}
