//  GDS3D, a program for viewing GDSII files in 3D.
//  Created by Jasper Velner and Michiel Soer, IC-Design Group, University of Twente: http://icd.el.utwente.nl
//
//  Copyright (C) 2026 Bertrand Pigeard
//  Copyright (C) 2012 IC-Design Group, University of Twente.
//
//  Based on gds2pov by Roger Light, http://atchoo.org/gds2pov/ / https://github.com/ralight/gds2pov
//  Copyright (C) 2004-2008 by Roger Light
//
//  This program is free software; you can redistribute it and/or
//  modify it under the terms of the GNU Lesser General Public
//  License as published by the Free Software Foundation; either
//  version 2.1 of the License, or (at your option) any later version.
//  
//  This program is distributed in the hope that it will be useful,
//  but WITHOUT ANY WARRANTY; without even the implied warranty of
//  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
//  Lesser General Public License for more details.
//  
//  You should have received a copy of the GNU Lesser General Public
//  License along with this program; if not, write to the Free Software
//  Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA

#ifndef __XCOMPONENT_ADAPTER_H__
#define __XCOMPONENT_ADAPTER_H__

#include <napi/native_api.h>
#include <ace/xcomponent/native_interface_xcomponent.h>

// NAPI module entry points (called from ArkTS):
//   gds3d.start(processFile: string, gdsFile: string, topcell?: string): boolean
//     Parse the given process definition and GDSII file and start rendering on the XComponent surface.
//     The files must live inside the application sandbox (e.g. getContext().filesDir or the cache directory).
//   gds3d.stop(): void
//     Stop rendering.

napi_value GDS3DAdapterInit(napi_env env, napi_value exports);

#endif
