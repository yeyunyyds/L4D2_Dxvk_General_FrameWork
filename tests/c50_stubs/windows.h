// SPDX-License-Identifier: MIT
// Reused from LDGF C10, f018aff3 tests/c09_holder.
#pragma once
using BOOL=int;
using HRESULT=int;
using DWORD=unsigned;
constexpr int TRUE=1,FALSE=0,S_OK=0,S_FALSE=1,IID_IUnknown=0;
constexpr bool SUCCEEDED(int hr){return hr>=0;}
constexpr bool FAILED(int hr){return hr<0;}
struct IUnknown {
 int refs=1;
 void AddRef(){++refs;}
 void Release(){--refs;}
 int QueryInterface(int,void** p){*p=this;AddRef();return S_OK;}
};
