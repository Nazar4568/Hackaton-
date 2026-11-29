import EmptyState from '../components/common/EmptyState';
import PageContainer from '../components/common/PageContainer';

export default function NeedsAttentionPage() {
  return (
    <PageContainer title="Needs attention">
      <EmptyState text="Coming in the next steps." />
    </PageContainer>
  );
}
