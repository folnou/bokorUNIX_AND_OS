#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/printk.h>
#include <linux/workqueue.h>
#include <linux/slab.h>
#include <linux/delay.h>
#include <linux/random.h>
#include <linux/atomic.h>

#define MIN_JOBS      3
#define MAX_JOBS      6
#define MIN_STAGES    3
#define MAX_STAGES    5
#define MIN_STAGE_MS  1000
#define MAX_STAGE_MS  2000
#define WQ_MAX_ACTIVE 2

enum job_state {
	JOB_QUEUED,
	JOB_RUNNING,
	JOB_DONE,
	JOB_CANCELLED,
};

struct job {
	struct work_struct work;
	int id;
	int stages;
	unsigned int stage_ms;
	atomic_t state;
};

static struct workqueue_struct *wq;
static struct job *jobs;
static int jobs_count;
static atomic_t stopping = ATOMIC_INIT(0);

static unsigned int rand_range(unsigned int min, unsigned int max)
{
	unsigned int v;

	get_random_bytes(&v, sizeof(v));
	return min + v % (max - min + 1);
}

static const char *state_name(int state)
{
	switch (state) {
	case JOB_QUEUED:
		return "queued";
	case JOB_RUNNING:
		return "running";
	case JOB_DONE:
		return "finished";
	case JOB_CANCELLED:
		return "cancelled";
	}
	return "unknown";
}

static void job_func(struct work_struct *work)
{
	struct job *job = container_of(work, struct job, work);
	int stage;

	atomic_set(&job->state, JOB_RUNNING);
	pr_info("job %d: started (%d stages, %u ms each)\n",
		job->id, job->stages, job->stage_ms);

	for (stage = 1; stage <= job->stages; stage++) {
		if (atomic_read(&stopping)) {
			atomic_set(&job->state, JOB_CANCELLED);
			pr_info("job %d: interrupted before stage %d/%d\n",
				job->id, stage, job->stages);
			return;
		}

		pr_info("job %d: stage %d/%d\n", job->id, stage, job->stages);
		msleep(job->stage_ms);
	}

	atomic_set(&job->state, JOB_DONE);
	pr_info("job %d: all %d stages completed\n", job->id, job->stages);
}

static int __init tsulab_wq_init(void)
{
	int i;

	pr_info("Welcome to the Tomsk State University\n");

	jobs_count = rand_range(MIN_JOBS, MAX_JOBS);
	jobs = kcalloc(jobs_count, sizeof(*jobs), GFP_KERNEL);
	if (!jobs)
		return -ENOMEM;

	wq = alloc_workqueue("tsulab_wq", WQ_UNBOUND, WQ_MAX_ACTIVE);
	if (!wq) {
		kfree(jobs);
		jobs = NULL;
		return -ENOMEM;
	}

	pr_info("queue created: max %d concurrent jobs, %d jobs to run\n",
		WQ_MAX_ACTIVE, jobs_count);

	for (i = 0; i < jobs_count; i++) {
		jobs[i].id = i + 1;
		jobs[i].stages = rand_range(MIN_STAGES, MAX_STAGES);
		jobs[i].stage_ms = rand_range(MIN_STAGE_MS, MAX_STAGE_MS);
		atomic_set(&jobs[i].state, JOB_QUEUED);
		INIT_WORK(&jobs[i].work, job_func);
	}

	for (i = 0; i < jobs_count; i++)
		queue_work(wq, &jobs[i].work);

	return 0;
}

static void __exit tsulab_wq_exit(void)
{
	int i;
	int done = 0;
	int cancelled = 0;

	atomic_set(&stopping, 1);

	for (i = 0; i < jobs_count; i++) {
		if (cancel_work_sync(&jobs[i].work))
			atomic_set(&jobs[i].state, JOB_CANCELLED);
	}

	destroy_workqueue(wq);
	wq = NULL;

	for (i = 0; i < jobs_count; i++) {
		int state = atomic_read(&jobs[i].state);

		pr_info("job %d: %s\n", jobs[i].id, state_name(state));
		if (state == JOB_DONE)
			done++;
		else
			cancelled++;
	}

	pr_info("summary: %d finished, %d cancelled, %d total\n",
		done, cancelled, jobs_count);

	kfree(jobs);
	jobs = NULL;

	pr_info("Tomsk State University forever!\n");
}

module_init(tsulab_wq_init);
module_exit(tsulab_wq_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("TSU lab 2: long jobs in a private workqueue");
