// SPDX-License-Identifier: BSD-2-Clause
#pragma once
// Construct and destroy outside the mapping lock. A successful publication
// transfers exactly one reference to the slot, released after registry removal.
template<class Ops> class AccountingOwnerLease {
    void *value;
public:
    explicit AccountingOwnerLease(void *owner):value(owner){if(value)Ops::retain(value);}
    ~AccountingOwnerLease(){if(value)Ops::release(value);}
    AccountingOwnerLease(const AccountingOwnerLease &)=delete;
    AccountingOwnerLease &operator=(const AccountingOwnerLease &)=delete;
    unsigned long long key() const{return reinterpret_cast<unsigned long long>(value);}
    void *detach(){void *owner=value;value=nullptr;return owner;}
};
