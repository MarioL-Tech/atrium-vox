#include "eyes_review.hpp"

namespace vox::eyes {
// Intentionally disconnected in the review link. No endpoint, polling,
// persisted grants, weak symbols, or build switch for synthetic approval.
void offer(const Review&,bool (*)()) {}
bool consumeOwnerAction(IdleOnce&) { return false; }
}
