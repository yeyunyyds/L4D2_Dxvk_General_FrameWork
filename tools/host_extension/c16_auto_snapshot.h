// SPDX-License-Identifier: MIT
#pragma once
#include "c16_mailbox.h"

namespace ldgf_c16 {
// Publish-side values are immutable after the corresponding ready flag.
// Read via Interlocked to acquire those writes. This helper has no GPU or
// renderer work and leaves the destination alone on rejection.
inline bool snapshotComplete(Page* input,Page& out) noexcept {
 if(!input||&out==input||
    InterlockedCompareExchange(&input->present,0,0)!=1||
    InterlockedCompareExchange(&input->rows[0].ready,0,0)!=1||
    InterlockedCompareExchange(&input->rows[1].ready,0,0)!=1)return false;
 const Page sample=*input;
 if(!sample.device||!sample.generation||!sample.epoch||!sample.serial||
    !sample.stageUid||sample.stageUid>=sample.presentUid)return false;
 const auto& a=sample.rows[0];
 const auto& b=sample.rows[1];
 if(a.format!=97||b.format!=44||a.width<8||a.height<8||
    a.width!=b.width||a.height!=b.height||
    a.completeUid<sample.presentUid||b.completeUid<sample.presentUid)return false;
 const auto valid=[](const Row& r) {
  return r.viewportKnown==1&&r.vw&&r.vh&&r.vx<=r.width&&r.vy<=r.height&&
       r.vw<=r.width-r.vx&&r.vh<=r.height-r.vy;
 };
 if(!valid(a)||!valid(b)||a.vx!=b.vx||a.vy!=b.vy||a.vw!=b.vw||a.vh!=b.vh)return false;
 out=sample;return true;
}
// Worker-side only. Neither file overwrites an existing path. Publish a
// completed diagnostic page by rename after successful disk flush, never
// leave a short final file. Paths must be preselected by the caller.
inline bool writeSnapshot(const wchar_t* temp,const wchar_t* final,const Page& sample) noexcept {
 const HANDLE file=CreateFileW(temp,GENERIC_WRITE,0,nullptr,CREATE_NEW,
     FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
 if(file==INVALID_HANDLE_VALUE)return false;
 DWORD written=0;
 const bool writtenAll=WriteFile(file,&sample,sizeof(sample),&written,nullptr)&&written==sizeof(sample);
 const bool synced=writtenAll&&FlushFileBuffers(file);
 const bool closed=CloseHandle(file)!=0;
 if(synced&&closed&&MoveFileExW(temp,final,MOVEFILE_WRITE_THROUGH))return true;
 DeleteFileW(temp);return false;
}
}
